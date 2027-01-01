#include <gameplay/ai/SoldierAnimator.hpp>

#include <gameplay/InsaneRun.hpp>
#include <gameplay/ai/SquadTactics.hpp>
#include <gameplay/network/CampaignRules.hpp>

#include <foundry/Mod.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/AI.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/MissionObjects.hpp>
#include <foundry/game/CharacterDrawing.hpp>
#include <foundry/game/CodeSearch.hpp>
#include <foundry/game/Posture.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace gameplay::ai
{
    namespace
    {
        using black::Vector3;
        using black::Vector4;
        using black::WeaponBones;
        using foundry::GPointer;
        using foundry::game::Posture;

        /// The third-person weapon socket was copied at USA 0x176C67..0x176C97. EDI
        /// still names the actor, before the title applies the barrel and suppressor.
        constexpr std::array EffectSites = {
            foundry::game::CodeSite{ { 0x00176CAC }, "8B 87 9C 02 00 00 85 C0 0F 29 44 24 20 0F 28 05 ? ? ? ? 0F 29 44 24 30" }
        };
        constexpr unsigned WeaponSocket = 0xA0; ///< World-space matrix on that call's stack.

        /// A private pair of rigid model and socket references for the queued draw.
        /// @note USA 0x16F6AA reads the world half of a frame with aligned moves, so each of them starts on 16 bytes.
        struct alignas(16) Equipment
        {
            black::WeaponFrame Frame;          ///< Both local and world transforms are consumed.
            black::CharacterAttachments Model; ///< Keeps the selected damage variant and attached geometry.
        };

        /// Stable model-space palette in the layout expected by BLACK's skin submission.
        struct alignas(16) Pose
        {
            black::MuzzleTransform Root;                                         ///< Unused remap -1 read by the skin uploader at USA 0x16F474.
            std::array<black::MuzzleTransform, WeaponBones::SoldierJoints> Skin; ///< Body and limbs.
            std::array<Equipment, 8> Items;                                      ///< Primary weapon followed by the seven attachment slots.
        };

        /// BLACK alternates two buffers. Keep another for a slot reused by a different rig.
        constexpr unsigned BufferCount = 3;
        static_assert(offsetof(Pose, Skin) == sizeof(black::MuzzleTransform));
        static_assert(offsetof(Pose, Items) % 16 == 0 && sizeof(Equipment) % 16 == 0);
        static_assert(std::tuple_size_v<decltype(Pose::Items)> == std::tuple_size_v<decltype(black::Character::Accessories)> + 1);

        /// @param body Current model frame.
        /// @param offset Lateral travel in world coordinates.
        /// @return Offset in the animated skeleton's coordinate system.
        Vector3 Local(const black::Character& body, const Vector3& offset) noexcept
        {
            Vector3 result;
            for (unsigned i = 0; i < 3; ++i)
            {
                const auto& axis = body.Basis[i].Direction;
                result[i] = offset[0] * axis[0] + offset[2] * axis[2];
            }
            return result;
        }

        /// @param body Current model frame.
        /// @param frame Model as queued in world space. The animator can already have
        ///              restored its local input after the gun was retargeted.
        /// @param motion Joint adjustment to compose before any barrel or silencer offset.
        void Place(const black::Character& body, black::WeaponFrame& frame, const Posture::Motion& motion) noexcept
        {
            const auto inverse = [&](Vector4& target, const Vector4& world, bool position)
            {
                const float x = world[0] - (position ? body.Position[0] : 0.f);
                const float y = world[1] - (position ? body.Position[1] : 0.f);
                const float z = world[2] - (position ? body.Position[2] : 0.f);
                for (unsigned i = 0; i < 3; ++i)
                {
                    const auto& axis = body.Basis[i].Direction;
                    target[i] = x * axis[0] + y * axis[1] + z * axis[2];
                }
            };
            inverse(frame.Local.Right, frame.World.Right, false);
            inverse(frame.Local.Up, frame.World.Up, false);
            inverse(frame.Local.Forward, frame.World.Forward, false);
            inverse(frame.Local.Position, frame.World.Position, true);
            motion.Apply(frame.Local);
            const auto rotate = [&](Vector4& target, const Vector4& local)
            {
                for (unsigned i = 0; i < 3; ++i)
                    target[i] = body.Basis[0].Direction[i] * local[0] + body.Basis[1].Direction[i] * local[1] + body.Basis[2].Direction[i] * local[2];
            };
            rotate(frame.World.Right, frame.Local.Right);
            rotate(frame.World.Up, frame.Local.Up);
            rotate(frame.World.Forward, frame.Local.Forward);
            rotate(frame.World.Position, frame.Local.Position);
            for (unsigned i = 0; i < 3; ++i)
                frame.World.Position[i] += body.Position[i];
        }

        /// @param rig Source of the model's socket hierarchy.
        /// @param mount Model to carry with its original joint.
        /// @param posture Solved motions, including neck compensation.
        /// @return Motion for the helmet, belt, or equipment carried with the shoulders.
        const Posture::Motion& Section(const black::WeaponRig& rig, const black::CharacterAttachments& mount, const Posture& posture) noexcept
        {
            const auto socket = rig.GetSocket(mount.Frame);
            if (socket && socket->Parent < WeaponBones::SoldierJoints)
            {
                const auto parent = static_cast<std::int32_t>(socket->Parent);
                const auto joints = rig.Bones->Joints;
                if (parent == joints[WeaponBones::Head] || parent == joints[WeaponBones::Neck])
                    return posture.Head;
                if (parent == joints[2])
                    return posture.Hips;
            }
            return posture.Chest;
        }

        /// @param body Model root.
        /// @param mount Draw slot, replaced only for this submission.
        /// @param item Storage retained through the queued draw.
        /// @param posture Solved motions for body and equipment.
        void Carry(const black::Character& body, GPointer<black::CharacterAttachments>& mount, Equipment& item, const Posture& posture) noexcept
        {
            if (!mount || !mount->Frame || !mount->GetModel())
                return;
            item.Model = *mount;
            item.Frame = *mount->Frame;
            Place(body, item.Frame, Section(*body.Rig, *mount, posture));
            item.Model.Frame = GPointer<const black::WeaponFrame>::Of(&item.Frame);
            mount = GPointer<black::CharacterAttachments>::Of(&item.Model);
        }

        /// @param body Active soldier with a controller and a stable script key.
        /// @param fraction Signed corner travel, measured from the unmodified gaze.
        /// @return Same horizontal offset used by CornerPeek at the sight and shot sites.
        Vector3 Travel(const black::Character& body, float fraction) noexcept
        {
            const auto& axis = body.View.Right.Direction;
            const float distance = -fraction * LeanPose::Reach;
            return { axis[0] * distance, 0.f, axis[2] * distance };
        }
    }

    SoldierAnimator::SoldierAnimator(foundry::ModContext& context, const InsaneRun& insane, const SquadTactics& simulation, network::CampaignRules& campaign) :
        machine(*context.Runner.Machine),
        run(insane),
        tactics(simulation),
        rules(campaign)
    {
        using black::WeaponRig;
        if (foundry::game::Present(foundry::game::CodeSearch(machine), "leaning weapon socket", EffectSites))
            context.Hooks.HookInstruction(EffectSites[0].Address, [this](bjit::hook::InstructionContext& cpu)
            {
                using bjit::guest::Register;
                const GPointer<const black::Character> body(cpu.GetRegister(Register::EDI));
                const auto* slot = body ? Find(*body) : nullptr;
                if (!slot)
                    return;
                const auto rig = body->Rig;
                if (!rig || !rig->Bones || !rig->Bones->Joints || rig->Bones->Weapon < 0 || !rig->Palette ||
                    !rig->Palette->Current || rig->Palette->Count != WeaponBones::SoldierJoints)
                    return;
                // The effect pass can precede the draw. Use a separate skin so a queued
                // draw cannot be overwritten. The title then supplies both the light
                // and the projected flash with the same adjusted world-space socket.
                std::array<black::MuzzleTransform, WeaponBones::SoldierJoints> skin;
                std::copy_n(rig->Palette->Current.Get(), skin.size(), skin.begin());
                const auto pose = Posture::Follow(skin, { rig->Bones->Joints.Get(), skin.size() }, Local(*body, slot->Offset));
                if (!pose)
                    return;
                GPointer<black::MuzzleTransform> socket(cpu.GetRegister(Register::ESP) + WeaponSocket);
                black::WeaponFrame weapon{ {}, *socket };
                Place(*body, weapon, pose->Chest);
                *socket = weapon.World;
            });
        if (WeaponRig::SelectDetail)
            context.Hooks.HookFunction(WeaponRig::SelectDetail, [this](auto& original, GPointer<WeaponRig> rig)
            {
                if (!rig || rig->FullDetail || !rig->Owner || rig->Owner->Rig != rig || !Find(*rig->Owner))
                    return original(rig);
                // The distance mask otherwise collapses individual links before the IK pass.
                struct Restore
                {
                    std::uint8_t& Flag;
                    ~Restore()
                    {
                        Flag = 0;
                    }
                } restore{ rig->FullDetail };
                rig->FullDetail = 1;
                original(rig);
            });
        drawing = foundry::GetRuntime().GetEvents().Subscribe<foundry::game::CharacterDrawing>([this](auto& draw)
        {
            Draw(draw);
        });
    }

    const SoldierAnimator::Slot* SoldierAnimator::Find(const black::Character& body) const noexcept
    {
        if (slots.empty() || !body.Brain || body.Brain->Index >= slots.size() || body.LifeState != black::Character::Alive || body.Health <= 0.f)
            return nullptr;
        const auto& slot = slots[body.Brain->Index];
        if (slot.Stamp != frame || slot.Key != body.Object.ID() || slot.Offset == Vector3{} || !slot.Buffers)
            return nullptr;
        return &slot;
    }

    void SoldierAnimator::Draw(foundry::game::CharacterDrawing& draw) const noexcept
    {
        if (!draw.Subject || !draw.Transforms)
            return;
        const auto& body = *draw.Subject;
        const auto* slot = Find(body);
        const auto rig = body.Rig;
        if (!slot || !rig || !rig->Bones || !rig->Bones->Joints || !rig->Palette || rig->Palette->Count != WeaponBones::SoldierJoints)
            return;

        auto& pose = GPointer<Pose>(slot->Buffers.GetAddress())[frame % BufferCount];
        std::copy_n(draw.Transforms.Get(), pose.Skin.size(), pose.Skin.begin());
        const auto posture = Posture::Follow(pose.Skin, { rig->Bones->Joints.Get(), pose.Skin.size() }, Local(body, slot->Offset));
        if (!posture)
            return;
        draw.Transforms = GPointer<black::MuzzleTransform>::Of(pose.Skin.data());
        Carry(body, draw.Primary, pose.Items[0], *posture);
        for (unsigned i = 0; i < draw.Accessories.size(); ++i)
            Carry(body, draw.Accessories[i], pose.Items[1 + i], *posture);
    }

    void SoldierAnimator::Update()
    {
        ++frame;
        const auto* world = run.IsActive() ? black::World::Get() : nullptr;
        const auto* pool = world && !world->Transition && world->LoadState == black::UnitSlot::Ready ? black::CharacterPool::Get() : nullptr;
        const auto* manager = pool ? black::AIManager::Get() : nullptr;
        if (!manager || launch != run.GetLaunch())
        {
            launch = run.GetLaunch();
            rules.GetPostures().Reset();
            next = {};
            if (!manager)
                return;
            ++frame;
        }

        const auto now = Clock::now();
        const bool guest = rules.IsGuest();
        const bool broadcast = rules.IsHost() && now >= next;
        network::LeanBatch batch;
        for (const auto body : pool->Active())
        {
            if (!body || !body->Brain || body->LifeState != black::Character::Alive || !(body->Health > 0.f) || !body->Object.ID())
                continue;
            const auto& brain = *body->Brain;
            if (!brain.IsRunning() || brain.Body != body || brain.Type < black::AIBrain::FirstEnemy || brain.Remove || brain.Index >= manager->Count)
                continue;

            const auto index = brain.Index;
            const auto key = body->Object.ID();
            if (index >= slots.size())
                slots.resize(index + 1);
            auto& slot = slots[index];
            if (slot.Key != key || slot.Stamp + 1 != frame)
            {
                slot.Key = key;
                slot.Offset = {};
                slot.Returns = 0;
                if (guest)
                    rules.GetPostures().Step(index, 0, 0.f, now);
            }
            slot.Stamp = frame;
            const auto offset = guest ? rules.GetPostures().Step(index, key, world->Timer.Delta, now) : Travel(*body, tactics.GetLean(brain));
            // A hit, reload or new navigation order cancels the firing lane immediately.
            // Finish the weight transfer on the rendered body instead of snapping upright.
            if (!guest && offset == Vector3{} && slot.Offset != Vector3{})
            {
                const auto& prior = slot.Offset;
                const float length = std::sqrt(prior[0] * prior[0] + prior[2] * prior[2]);
                const float travel = std::max(world->Timer.Delta, 0.f) * 2.8f;
                if (length > travel)
                    for (auto& value : slot.Offset)
                        value *= 1.f - travel / length;
                else
                    slot.Offset = {};
            }
            else
                slot.Offset = offset;
            const bool leaning = slot.Offset != Vector3{};
            if (leaning && rules.HasLocalPlayer() && !slot.Buffers && now >= slot.Retry)
            {
                if (!slot.Buffers.Reserve(machine, BufferCount * sizeof(Pose)))
                    slot.Retry = now + std::chrono::seconds(1);
            }
            if (!broadcast || (!leaning && !slot.Returns))
                continue;
            const auto sample = network::SoldierLean::Make(key, slot.Offset);
            if (!sample.IsValid())
                continue;
            slot.Returns = leaning ? 2 : slot.Returns - 1;
            batch.Entries[batch.Count++] = sample;
            if (batch.Count == batch.Limit)
            {
                rules.SendPostures(batch);
                batch.Count = 0;
            }
        }
        if (broadcast)
        {
            if (batch.Count)
                rules.SendPostures(batch);
            next = now + network::RemotePoseTable::Interval;
        }
    }
}
