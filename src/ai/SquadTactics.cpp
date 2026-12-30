#include <gameplay/ai/SquadTactics.hpp>

#include <gameplay/InsaneRun.hpp>
#include <gameplay/network/CampaignRules.hpp>

#include <foundry/Logger.hpp>
#include <foundry/Mod.hpp>
#include <foundry/black/AI.hpp>
#include <foundry/black/Collision.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/MissionObjects.hpp>
#include <foundry/black/Weapon.hpp>

#include <cmath>

namespace gameplay::ai
{
    namespace
    {
        using bjit::guest::Register;
        using foundry::GPointer;

        /// Sighting, combat and movement decisions reached by native controllers.
        ///
        /// @note USA 0x1AD651 tests the sight ray. A hit reaches 0x1AD65E. A successful visual test
        ///       at 0x1AD5BB reaches the nearest-candidate comparison at 0x1AD5CD. Both have the
        ///       senses in EDI and the candidate in EBX. TargetRecord::LastSeen can advance between
        ///       these tests. At 0x1E5F49 and 0x1E5F54 EDI holds the same brain before and after
        ///       the call that resolves the four angles and primary trigger for the current step.
        ///       State 20's update at 0x1A590F calls 0x19D5F0 on every frame. At 0x19D74F it has
        ///       navigation in ESI and its post in EDI, about to request that point again.
        constexpr std::array Sites = {
            foundry::game::CodeSite{ { 0x001AD5CD }, "0F 2F C4 76 08 F3 0F 11 67 08 89 5F 04 8B 44 24 24" },
            foundry::game::CodeSite{ { 0x001AD65E }, "8B 8B 78 03 00 00 8B D6 D3 E2 8B 4F 2C F7 D2 23 CA 89 4F 2C" },
            foundry::game::CodeSite{ { 0x001E5F54 }, "8D B7 A0 1F 00 00 E8 ? ? ? ? E8 ? ? ? ? 5E 5F 5B C3" },
            foundry::game::CodeSite{ { 0x0019D74F }, "6A 01 C6 46 34 01 E8 ? ? ? ? 84 C0 74 40 8B 4B 04 8B 81 50 08 00 00" },
            foundry::game::CodeSite{ { 0x001E5F49 }, "8D 9F 60 06 00 00 E8 ? ? ? ? 8D B7 A0 1F 00 00 E8 ? ? ? ?" }
        };

        /// Reused inputs and output for BLACK's aligned loads.
        struct alignas(16) Probe
        {
            black::Vector4 Destination; ///< Point at the soldier's feet.
            black::Vector4 Start;       ///< Prospective firing position.
            black::Vector4 End;         ///< Last observed position at chest height.
            black::WorldHit Hit;        ///< First obstruction.
        };

        /// @param body Character at the time of the update.
        /// @return Identity without retaining any title address.
        Actor Identity(const black::Character& body) noexcept
        {
            return { body.TargetID, body.Object.ID() };
        }

        /// @param body Character at the time of the update.
        /// @return World placement without the fourth word.
        black::Vector3 Feet(const black::Character& body) noexcept
        {
            return { body.Position[0], body.Position[1], body.Position[2] };
        }

        /// @param body Character being considered.
        /// @return Whether this is a live occupant of its targeting slot.
        bool IsAlive(const black::Character& body) noexcept
        {
            return body.TargetID >= 0 && body.LifeState == black::Character::Alive && body.Health > 0.f;
        }

        /// @param brain Controller being updated.
        /// @param world Current level.
        /// @return Whether this controller runs a hostile soldier.
        bool IsEnemy(const black::AIBrain& brain, const black::World& world) noexcept
        {
            return brain.IsRunning() && !brain.Remove && brain.Type >= black::AIBrain::FirstEnemy &&
                   brain.Body->Type != black::Character::Player && brain.Body->Group != world.Local.Group && IsAlive(*brain.Body);
        }

        /// Reads BLACK's choice without updating target scores.
        ///
        /// @param brain Current observer.
        /// @return Selected targeting slot, negative when none.
        std::int32_t Selected(const black::AIBrain& brain) noexcept
        {
            return static_cast<unsigned>(brain.Selected) < brain.Targets.size() ? brain.Targets[brain.Selected].ID : -1;
        }

        /// @param brain Hostile controller after BLACK's state update.
        /// @return Whether the soldier is tracking a threat independently.
        /// @note Veblensk's riflemen fight in 34/35 or 34/36, with 37 and a firing state on top.
        ///       Scripted arrivals use 34/22, rocket crews 51. Exclude orders, traversals and specials.
        bool IsTracking(const black::AIBrain& brain) noexcept
        {
            const auto& states = brain.States;
            return brain.Depth == 4 && states[0] == 34 && (states[1] == 35 || states[1] == 36) &&
                   states[2] == 37 && (states[3] == 15 || states[3] == 17 || states[3] == 19 || states[3] == 20) &&
                   (!brain.Behaviour || brain.Behaviour.Get() == &brain.Bursts || brain.Behaviour.Get() == &brain.SingleShots) &&
                   brain.Navigation.Brain.Get() == &brain && !brain.Member.Group && !brain.Melee && !brain.Throw &&
                   !brain.Body->Kinematic && !brain.Body->Carried.Busy && brain.Body->Carried.Weapon;
        }

        /// @param brain Current hostile controller.
        /// @return Whether the soldier is in ordinary infantry combat and can request a step.
        bool IsFighting(const black::AIBrain& brain) noexcept
        {
            return IsTracking(brain) && brain.Behaviour && brain.States[3] != 15;
        }
    }

    bool SquadTactics::Supported(const foundry::game::CodeSearch& code)
    {
        return black::World::Current && black::World::Load && black::CharacterPool::Release && black::Character::Die &&
               black::AIManager::Current && black::AINavigation::CanStep && black::AINavigation::Step &&
               black::WorldHit::Trace && foundry::game::Present(code, "insane tactics", Sites);
    }

    SquadTactics::SquadTactics(foundry::ModContext& context, const InsaneRun& insane, const network::CampaignRules& campaign) :
        run(insane),
        rules(campaign),
        trace(context.Host.Options.DebugHTTP != 0)
    {
        if (!scratch.Reserve(*context.Runner.Machine, sizeof(Probe)))
        {
            foundry::Logger::Error("insane tactics: no storage for navigation probes");
            return;
        }
        context.Hooks.HookFunction(black::World::Load, [this](auto& original, GPointer<black::World> world)
        {
            if (time >= 0.f)
            {
                squad.Handover();
                time = -1.f;
            }
            return original(world);
        });
        context.Hooks.HookFunction(black::CharacterPool::Release, [this](auto& original, GPointer<black::CharacterPool> pool, GPointer<black::Character> body)
        {
            if (body && time >= 0.f)
                squad.Retire(body->TargetID);
            original(pool, body);
        });
        context.Hooks.HookFunction(black::Character::Die, [this](auto& original, std::uint32_t noise, GPointer<void> manager, GPointer<black::Character> body, auto... rest)
        {
            if (body && time >= 0.f)
                squad.Retire(body->TargetID);
            original(noise, manager, body, rest...);
        });
        for (std::size_t i = 0; i < 2; ++i)
            context.Hooks.HookInstruction(Sites[i].Address, [this, visible = i == 0](bjit::hook::InstructionContext& cpu)
            {
                const GPointer<const black::Hearing> senses(cpu.GetRegister(Register::EDI));
                const GPointer<const black::Character> target(cpu.GetRegister(Register::EBX));
                if (senses && senses->Brain && target)
                    Observe(*senses->Brain, *target, visible);
            });
        context.Hooks.HookInstruction(Sites[4].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const GPointer<const black::AIBrain> brain(cpu.GetRegister(Register::EDI));
            if (brain && run.IsActive() && !rules.IsGuest())
                before = brain->Angles;
        });
        context.Hooks.HookInstruction(Sites[2].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const GPointer<black::AIBrain> brain(cpu.GetRegister(Register::EDI));
            if (brain)
                Think(*brain);
        });
        context.Hooks.HookInstruction(Sites[3].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const GPointer<black::AINavigation> nav(cpu.GetRegister(Register::ESI));
            const auto* world = GetScene();
            if (!world || !nav || !nav->Brain || !IsEnemy(*nav->Brain, *world) || !IsFighting(*nav->Brain))
                return;
            // Reuse the point already copied by BLACK. Its own collision, progress and arrival tests
            // still run. No script post is rewritten, and a replacement order always takes precedence.
            if (squad.IsAdvancing(Identity(*nav->Brain->Body), Selected(*nav->Brain), nav->Destination, time))
                cpu.GetRegister(Register::EDI) = GPointer<const black::Vector4>::Of(&nav->Destination).GetAddress();
        });
    }

    float SquadTactics::GetLean(const black::AIBrain& brain) const noexcept
    {
        if (time < 0.f || !run.IsActive() || rules.IsGuest() || !brain.IsRunning() || brain.Remove || !IsAlive(*brain.Body))
            return 0.f;
        return squad.GetLean(Identity(*brain.Body));
    }

    const black::World* SquadTactics::GetScene() noexcept
    {
        const auto* world = run.IsActive() && !rules.IsGuest() ? black::World::Get() : nullptr;
        if (!world || world->LoadState != black::UnitSlot::Ready || world->Transition || !std::isfinite(world->Timer.Time))
        {
            if (time >= 0.f)
            {
                squad.Handover();
                time = -1.f;
            }
            return nullptr;
        }
        if (launch != run.GetLaunch() || session != rules.GetSession() || level != world->Level)
        {
            squad.Reset();
            launch = run.GetLaunch();
            session = rules.GetSession();
            level = world->Level;
        }
        else if (time >= 0.f && (unit != world->Unit || world->Timer.Time < time))
            squad.Handover();
        if (time != world->Timer.Time && !IsAlive(world->Local))
            squad.Retire(world->Local.TargetID);
        time = world->Timer.Time;
        unit = world->Unit;
        return world;
    }

    void SquadTactics::Observe(const black::AIBrain& brain, const black::Character& target, bool visible) noexcept
    {
        const auto* world = GetScene();
        if (!world || !IsEnemy(brain, *world) || target.Group != world->Local.Group || !IsAlive(target))
            return;
        auto opponent = Identity(target);
        if (&target == &world->Local && rules.HasLocalPlayer())
            opponent.Player = 0;
        else if (const auto player = rules.GetPlayer(opponent.Key, opponent.ID))
            opponent.Player = player;
        if (visible)
            squad.See(Identity(*brain.Body), opponent, Feet(target), time);
        else
            squad.Block(Identity(*brain.Body), opponent, time);
    }

    void SquadTactics::Think(black::AIBrain& brain)
    {
        const auto* world = GetScene();
        if (!world || !IsEnemy(brain, *world))
            return;
        const auto& body = *brain.Body;
        const auto shield = body.GetShield();
        const auto weapon = body.Carried.Weapon;
        const auto fire = weapon ? weapon->Primary.Get() : nullptr;
        // At most the last few rounds before an empty magazine. Count a small magazine proportionally.
        const bool low = fire && (!fire->Rounds || (fire->Settings && fire->Rounds <= 6 && fire->Rounds * 5u <= fire->Settings->MagazineSize));
        Soldier soldier = {
            Identity(body), body.Group,
            Selected(brain),
            Feet(body), brain.Angles[0], IsFighting(brain), brain.Navigation.Mode != 0,
            shield && shield->GetModel(), brain.Fire != 0,
            body.Hit || brain.Reload || low,
            weapon && weapon->Definition ? GetRole(weapon->Definition->Name) : WeaponRole::General
        };
        if (soldier.Mobile || IsTracking(brain))
        {
            if (!squad.Turn(soldier, before, brain.Angles, brain.AimYaw, time, world->Timer.Delta))
            {
                brain.Fire = 0;
                soldier.Firing = false;
            }
            soldier.Yaw = brain.Angles[0];
        }
        auto step = squad.Update(soldier, time);
        if (!step || !black::AIManager::Get())
            return;
        if (!Move(brain, *step, step->Destination))
        {
            if (!step->Alternate || !Move(brain, *step, *step->Alternate))
                return;
            step->Destination = *step->Alternate;
        }
        squad.Accepted(soldier.Self, *step, time);
        if (trace)
        {
            const auto index = static_cast<unsigned>(step->Reason);
            constexpr std::array Names = { "shield", "screen", "clear", "flank", "hold", "peek", "route", "advance", "support" };
            foundry::Logger::Info("insane tactics: {} soldier {} partner {} target {} from {:.2f},{:.2f} to {:.2f},{:.2f}", Names[index], soldier.Self.ID, step->Partner.ID, soldier.Selected, soldier.Position[0], soldier.Position[2], step->Destination[0], step->Destination[2]);
        }
    }

    bool SquadTactics::Move(black::AIBrain& brain, const Step& step, const black::Vector3& end)
    {
        const GPointer<Probe> probe(scratch.GetAddress());
        const auto nav = GPointer<black::AINavigation>::Of(&brain.Navigation);
        const auto destination = GPointer<const black::Vector4>::Of(&probe->Destination);
        const auto& from = brain.Body->Position;
        // Check the floor midway too. A clear chest-height corridor can still span a gap.
        probe->Destination = { (from[0] + end[0]) * .5f, from[1], (from[2] + end[2]) * .5f, 0.f };
        if (!black::AINavigation::CanStep(nav, destination))
            return false;
        probe->Destination = { end[0], end[1], end[2], 0.f };
        if (!black::AINavigation::CanStep(nav, destination))
            return false;
        if (step.Reason != Tactic::Shield && step.Reason != Tactic::Screen)
        {
            probe->Start = { end[0], end[1] + 1.35f, end[2], 0.f };
            probe->End = { step.LastSeen[0], step.LastSeen[1] + 1.f, step.LastSeen[2], 0.f };
            probe->Hit = {};
            if (black::WorldHit::Trace(GPointer<const black::Vector4>::Of(&probe->Start), GPointer<const black::Vector4>::Of(&probe->End), *black::World::Current, black::WorldHit::Ground, 0, 0, GPointer<black::WorldHit>::Of(&probe->Hit)))
                return false;
        }
        return black::AINavigation::Step(nav, destination, 1u);
    }
}
