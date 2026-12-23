#include <gameplay/Lean.hpp>

#include <foundry/GAllocator.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/Display.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/Weapon.hpp>

#include <bjit/hook/Manager.hpp>

#include <cmath>

namespace gameplay
{
    using foundry::GPointer;

    /// @note The player's view updates meet at 0x1E605E with the character in EBX. Both the view model
    ///       and the weapon attachments multiply by this transform, at 0x1D2651 and 0x17F0D8 respectively.
    constinit const std::array<foundry::game::CodeSite, 1> Lean::Sites = { {
        { { 0x001E605E }, "8D BC 24 D0 00 00 00 8B F3 C7 05 ? ? ? ? 00 00 00 00" },
    } };

    Lean::Lean(foundry::ModContext& context) :
        left(foundry::GetRuntime().GetFeatures().GetSettings(), context.ID, "lean_left", { "gameplay-enhancements/lean_left", foundry::input::DesktopKeys::Code("Q"), 10 }),
        right(foundry::GetRuntime().GetFeatures().GetSettings(), context.ID, "lean_right", { "gameplay-enhancements/lean_right", foundry::input::DesktopKeys::Code("E"), 11 })
    {
        left.SetActive(false);
        right.SetActive(false);
        context.Hooks.HookInstruction(Sites[0].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            auto* world = black::World::Get();
            const GPointer<black::Character> player(cpu.GetRegister(bjit::guest::Register::EBX));
            if (!world || player.Get() != &world->Local)
                return;
            const auto* camera = black::Camera::Get();
            const auto* display = black::Display::Get();
            const auto weapon = player->Carried.Weapon;
            if (!camera || !camera->Active || !display || display->Camera.Target.Get() != &camera->View ||
                player->LifeState != black::Character::Alive || !(player->Health > 0.f) || !weapon)
            {
                left.SetActive(false);
                right.SetActive(false);
                pose = {};
                return;
            }
            Update(player->View, world->Timer.Delta, weapon->Aiming != 0);
        });
    }

    const black::WorldHit* Lean::Trace(const black::Vector3& eye, const black::Vector3& sweep)
    {
        constexpr std::uint32_t Mask = alignof(Probe) - 1;
        if (!probe)
        {
            // The mod stops after title execution. Keep this one scratch block with the title heap.
            const auto storage = foundry::GAllocator::Allocate<std::byte>(sizeof(Probe) + Mask);
            if (!storage)
                return nullptr;
            probe = (storage + ((0u - storage.GetAddress()) & Mask)).As<Probe>();
        }
        probe->Start = { eye[0], eye[1], eye[2], 0.f };
        probe->End = { eye[0] + sweep[0], eye[1] + sweep[1], eye[2] + sweep[2], 0.f };
        probe->Hit = {};
        if (!black::WorldHit::Trace(GPointer<const black::Vector4>::Of(&probe->Start), GPointer<const black::Vector4>::Of(&probe->End), *black::World::Current, black::WorldHit::Ground, 0, 0, GPointer<black::WorldHit>::Of(&probe->Hit)))
        {
            probe->Hit.Fraction = 1.f;
            probe->Hit.Normal = {};
        }
        return &probe->Hit;
    }

    void Lean::Update(black::CameraMatrix& view, float delta, bool aiming)
    {
        left.SetActive(aiming);
        right.SetActive(aiming);
        const float direction = float(right.IsHeld()) - float(left.IsHeld());

        pose.Step(pose.IsFacingCover(view) ? direction : 0.f, delta);
        if (pose.Amount == 0.f)
            return;
        const auto& eye = view.Position.Direction;
        if (pose.NeedsWall(view))
        {
            const auto& side = view.Right.Direction;
            constexpr float Range = 1.65f;
            const black::Vector3 forward = { -side[2] * Range, 0.f, side[0] * Range };
            const auto* wall = Trace(eye, forward);
            if (wall && wall->Fraction == 1.f)
            {
                // A view already grazing the edge can miss the face directly in front of the shoulder.
                const float inward = std::copysign(LeanPose::Reach, pose.Amount);
                wall = Trace(eye, { forward[0] + inward * side[0], 0.f, forward[2] + inward * side[2] });
            }
            if (!wall)
            {
                pose = {};
                return;
            }
            pose.Align(view, { wall->Normal[0], wall->Normal[1], wall->Normal[2] });
        }
        const auto sweep = pose.Sweep(view);
        const auto* obstruction = Trace(eye, sweep);
        pose.Apply(view, sweep, obstruction ? obstruction->Fraction : 0.f);
    }
}
