#include <gameplay/PlayerMovement.hpp>

#include <gameplay/WeaponSettings.hpp>
#include <gameplay/network/CampaignRules.hpp>

#include <foundry/GAllocator.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/Display.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/ResourceKey.hpp>
#include <foundry/black/Weapon.hpp>
#include <foundry/game/PlayerMovement.hpp>
#include <foundry/game/PlayerView.hpp>
#include <foundry/host/Input.hpp>

#include <bjit/hook/Manager.hpp>

#include <cmath>

namespace gameplay
{
    using foundry::GPointer;

    namespace
    {
        /// @param player Live local player, with a weapon equipped.
        /// @return Current movement intent and native takeover conditions.
        Stride Intent(const black::Character& player) noexcept
        {
            const auto& pad = player.Controls;
            const auto& weapon = *player.Carried.Weapon;
            const auto action = player.FireRequest;
            const bool busy = weapon.State || action == black::AnimationRequest::Fire || action == black::AnimationRequest::Reload ||
                              action == black::AnimationRequest::Throw || action == black::AnimationRequest::Strike;
            return { pad.Forward, pad.Strafe, player.Crouch != 0, pad.AimWanted || weapon.Aiming, busy };
        }
    }

    /// @note The player's view updates meet at 0x1E605E with the character in EBX. Both the view model
    ///       and the weapon attachments multiply by this transform, at 0x1D2651 and 0x17F0D8 respectively.
    ///       At 0x1CC499 ESI is the active controller. 0x1CC517 sets the standing cap to 4.5.
    ///       0x1CC71B retains the native multiplier in XMM0 before scaling by the cap in XMM3.
    constinit const std::array<foundry::game::CodeSite, 2> PlayerMovement::Sites = { {
        { { 0x001E605E }, "8D BC 24 D0 00 00 00 8B F3 C7 05 ? ? ? ? 00 00 00 00" },
        { { 0x001CC71B }, "0F 28 E0 F3 0F 59 E3 0F 2F CC 76 2B F3 0F 5E C1 0F" },
    } };

    PlayerMovement::Actions::Actions(foundry::ModContext& context) :
        Left(foundry::GetRuntime().GetFeatures().GetSettings(), context.ID, "lean_left", { "gameplay-enhancements/lean_left", foundry::input::DesktopKeys::Code("Q"), 10 }),
        Right(foundry::GetRuntime().GetFeatures().GetSettings(), context.ID, "lean_right", { "gameplay-enhancements/lean_right", foundry::input::DesktopKeys::Code("E"), 11 }),
        Run(foundry::GetRuntime().GetFeatures().GetSettings(), context.ID, "sprint", { "gameplay-enhancements/sprint", foundry::input::keys::Shift, foundry::host::ControllerPad::Black })
    {
        Left.SetActive(false);
        Right.SetActive(false);
        Run.SetActive(false);
    }

    PlayerMovement::PlayerMovement(foundry::ModContext& context, network::CampaignRules& campaign, const WeaponSettings& settings, bool local) :
        controls(settings)
    {
        movement = foundry::GetRuntime().GetEvents().Subscribe<foundry::game::PlayerMovementBuilding>([&campaign](auto& step)
        {
            auto* player = campaign.GetMovement(step.Context, step.Connection);
            if (!player || !player->Running(step.Placement, network::CampaignRules::Clock::now()))
                return;
            const Stride request{ step.Forward, step.Strafe, step.Crouched, step.Aiming, step.Busy };
            step.Limit = request.RunningLimit(step.Limit);
        });
        views = foundry::GetRuntime().GetEvents().Subscribe<foundry::game::PlayerViewBuilding>([this, &campaign](auto& view)
        {
            if (auto* player = campaign.GetMovement(view.Context, view.Connection))
            {
                const auto direction = player->Direction(view.Placement, view.Aiming, network::CampaignRules::Clock::now());
                Apply(player->Pose, view.Frame, view.Delta, direction);
            }
        });
        if (!local)
            return;
        actions.emplace(context);
        context.Hooks.HookInstruction(Sites[1].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const auto* world = black::World::Get();
            const GPointer<black::LookController> pad(cpu.GetRegister(bjit::guest::Register::ESI));
            if (!world || pad.Get() != &world->Local.Controls)
                return;
            const auto& localPlayer = world->Local;
            actions->Running = false;
            if (!actions->Run.IsHeld() || !localPlayer.Carried.Weapon || localPlayer.LifeState != black::Character::Alive || !(localPlayer.Health > 0.f))
                return;
            auto& maximum = cpu.GetXMM(3).F32[0];
            const float limit = Intent(localPlayer).RunningLimit(maximum);
            actions->Running = limit > maximum;
            maximum = limit;
        });
        context.Hooks.HookInstruction(Sites[0].Address, [this, &campaign](bjit::hook::InstructionContext& cpu)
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
                actions->Left.SetActive(false);
                actions->Right.SetActive(false);
                actions->Run.SetActive(false);
                actions->Running = false;
                actions->Gait = {};
                actions->Pose = {};
                if (campaign.IsGuest())
                    campaign.SendMovement(0, false, network::CampaignRules::Clock::now());
                return;
            }
            actions->Left.SetActive(weapon->Aiming != 0);
            actions->Right.SetActive(weapon->Aiming != 0);
            const auto direction = static_cast<std::int8_t>(actions->Right.IsHeld() - actions->Left.IsHeld());
            actions->Run.SetActive(true);
            const auto request = Intent(*player);
            const bool running = actions->Running && actions->Run.IsHeld() && !direction && request.CanSprint();
            if (campaign.IsGuest())
                campaign.SendMovement(direction, running, network::CampaignRules::Clock::now());
            Apply(actions->Pose, player->View, world->Timer.Delta, direction);
            actions->Gait.Advance(world->Timer.Time, player->Position, running, request.Busy || request.Aiming || request.Crouched);
            actions->Gait.Camera(player->View, float(controls.Page.Value(WeaponSettings::Motion)) * .01f);
        });
    }

    void PlayerMovement::Carry(black::MuzzleTransform& root, std::uint64_t weapon) const noexcept
    {
        if (!actions || !(actions->Gait.Amount() > 0.f))
            return;
        const bool shouldered = weapon == *black::ResourceKey::Encode("BG1_RPG");
        actions->Gait.Carry(root, float(controls.Page.Value(WeaponSettings::Motion)) * .01f, shouldered);
    }

    const black::WorldHit* PlayerMovement::Trace(const black::Vector3& eye, const black::Vector3& sweep)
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

    void PlayerMovement::Apply(LeanPose& pose, black::CameraMatrix& view, float delta, float direction)
    {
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
