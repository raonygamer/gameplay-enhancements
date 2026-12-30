#include <gameplay/encounters/EncounterDirector.hpp>

#include <gameplay/InsaneRun.hpp>
#include <gameplay/network/CampaignRules.hpp>

#include <foundry/Logger.hpp>
#include <foundry/Mod.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/CharacterModels.hpp>
#include <foundry/black/Collision.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/MissionObjects.hpp>
#include <foundry/black/Sound.hpp>
#include <foundry/debug/MissionTools.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gameplay::encounters
{
    /// Checks performed once for each optional arrival.
    namespace
    {
        using foundry::GPointer;
        using namespace foundry::script;

        /// Reused in title memory for the aligned vector loads in WorldHit::Trace.
        struct alignas(16) Probe
        {
            black::WorldHit Hit;   ///< First static surface.
            black::Vector4 Eye;    ///< Observer eye position.
            black::Vector4 Target; ///< Sample on the incoming soldier.
        };

        /// Only a due entrance pays for this scan. The behaviour list can grow independently of the brains.
        ///
        /// @param manager Pools shared by every character in the active units.
        /// @return Whether two brains and behaviours would remain for the original scripts.
        bool HasRoom(const black::AIManager& manager)
        {
            if (!manager.Free || !manager.Free->NextFree || !manager.Free->NextFree->NextFree ||
                !manager.Behaviours || !manager.Used)
                return false;
            unsigned available = 0;
            for (unsigned i = 0; i < manager.Count; ++i)
                if (!manager.Used[i] && manager.Behaviours[i] && ++available >= 3)
                    return true;
            return false;
        }

        /// @param world Current level, including its shared bodies.
        /// @param slot Incoming or activated unit.
        /// @param type Character type referenced by the new infantry.
        /// @return Whether a resident package supplies the requested body.
        /// @note CharacterPool::Types may still point into a departed unit at USA 0x1C4C30.
        bool HasModel(const black::World& world, const black::UnitSlot& slot, std::uint32_t type)
        {
            return (slot.Stage && slot.Stage->Models && slot.Stage->Models->Has(type)) ||
                   (world.GunSounds && world.GunSounds->Characters && world.GunSounds->Characters->Has(type));
        }
    }

    EncounterDirector::EncounterDirector(foundry::ModContext& context, const InsaneRun& insane, const network::CampaignRules& campaign) :
        run(insane),
        rules(campaign),
        trace(context.Host.Options.DebugHTTP != 0)
    {
        using namespace black;
        auto& events = foundry::GetRuntime().GetEvents();
        changed = events.Subscribe<UnitChanged>([this](const UnitChanged& event)
        {
            const auto& location = event.Location;
            if (location.Level >= loads.size() || location.Number <= 0 || location.Number > static_cast<int>(EncounterPlan::UnitCount))
                return;
            auto& resident = loads[location.Level][location.Number - 1];
            if (event.State == Phase::Released)
            {
                auto load = location.Load;
                resident.Insane.compare_exchange_strong(load, 0);
                load = location.Load;
                resident.Installed.compare_exchange_strong(load, 0);
            }
            else if (trace && event.State == Phase::Activated && resident.Installed.load() == location.Load)
                foundry::Logger::Info("encounters: level {} unit {} load {} visit {}", location.Level, location.Number, location.Load, event.Visits);
        });
        preparing = events.Subscribe<Preparing>([this](Preparing& event)
        {
            Prepare(event);
        });
        reusing = events.Subscribe<Reusing>([this](Reusing& event)
        {
            const auto& location = event.Location;
            if (location.Stage != 1 || EncounterPlan::GetPosts(location.Level, location.Number).empty())
                return;

            // INSANE and Black Ops both use native difficulty 3. Rebuild through every
            // contributor when the selected rule changes, including the Veblensk breach.
            const auto& resident = loads[location.Level][location.Number - 1];
            if ((resident.Insane.load() == location.Load) != run.IsActive())
                event.Reload();
        });

        if (!CharacterSpawn::Enlist || !CharacterSpawn::Spawn || !CharacterModels::TypeKeys || !World::Current ||
            !WorldHit::Trace || !CharacterPool::Current || !AIManager::Current || !scratch.Reserve(*context.Runner.Machine, sizeof(Probe)))
        {
            foundry::Logger::Warn("encounters: optional posts unavailable");
            return;
        }

        // At 0x1B276F ordinary infantry take the level weapon even when their record names a different one.
        // Match our hold and the exact template before supplying the gun. Guests use the same native constructor.
        context.Hooks.HookFunction(CharacterSpawn::Enlist, [this](auto& original, GPointer<SpawnRecord> record, GPointer<std::uint32_t> manager, std::uint32_t type, GPointer<CharacterDefinition> definition, std::uint32_t low, std::uint32_t high, std::uint32_t gunLow, std::uint32_t gunHigh, auto... rest)
        {
            if (record && record->Order[1] == Post::OrderDomain)
                if (const auto* post = Identify(*record); post && type == AIBrain::FirstEnemy + post->Class)
                {
                    gunLow = record->Weapon[0];
                    gunHigh = record->Weapon[1];
                }
            return original(record, manager, type, definition, low, high, gunLow, gunHigh, rest...);
        });
        context.Hooks.HookFunction(CharacterSpawn::Spawn, [this](auto& original, GPointer<CharacterSpawn> point)
        {
            if (!point || point->Object.Key[1] != Post::SpawnDomain || !point->Record || rules.IsGuest())
                return original(point);
            const auto* post = Identify(*point->Record);
            if (!post || point->Object.Key != post->GetKey())
                return original(point);

            // A success consumes this one optional entrance at 0x1B30D2. Never postpone it until the
            // player is already in the room. Original arrivals and guest replication bypass this check.
            const auto* world = World::Get();
            std::string_view reason = world ? Check(*world, *post) : "no level";
            if (reason.empty() && !original(point))
                reason = "native pool full";
            if (trace)
                foundry::Logger::Info("encounters: level {} unit {} post {} {}", post->Level, post->Unit, post->Number, reason.empty() ? "arrived" : reason);
            return true;
        });
    }

    void EncounterDirector::Prepare(Preparing& event)
    {
        const auto& location = event.Location;
        if (location.Stage != 1 || !run.IsActive())
            return;
        const auto posts = EncounterPlan::GetPosts(location.Level, location.Number);
        if (posts.empty())
            return;
        auto& resident = loads[location.Level][location.Number - 1];
        resident.Insane.store(location.Load);
        if (!scratch)
            return;
        const auto* world = black::World::Get();
        if (!world || world->Level != location.Level)
            return;

        auto& weapons = foundry::GetRuntime().GetMissionTools().GetWeapons();
        for (const auto& post : posts)
        {
            if (!HasModel(*world, event.Slot, black::AIBrain::FirstEnemy + post.Class) || !weapons.Require(post.Weapon))
            {
                foundry::Logger::Warn("encounters: level {} unit {} post {} missing model or gun", post.Level, post.Unit, post.Number);
                return;
            }
        }
        if (const auto result = EncounterPlan::Install(event.Script, posts); !result)
        {
            foundry::Logger::Warn("encounters: level {} unit {} unchanged: {}", location.Level, location.Number, result.error());
            return;
        }
        resident.Installed.store(location.Load);
        if (trace)
            foundry::Logger::Info("encounters: level {} unit {} load {} posts {}", location.Level, location.Number, location.Load, posts.size());
    }

    const Post* EncounterDirector::Identify(const black::SpawnRecord& record) const noexcept
    {
        const auto* post = EncounterPlan::Find({ record.Order[0], Post::SpawnDomain });
        if (!post || post->GetOrder() != record.Order || post->Class != record.Class || post->Placement != record.Placement ||
            record.Weapon[0] != static_cast<std::uint32_t>(post->Weapon) || record.Weapon[1] != post->Weapon >> 32 ||
            !loads[post->Level][post->Unit - 1].Installed.load() || !run.IsActive())
            return nullptr;
        return post;
    }

    std::string_view EncounterDirector::Check(const black::World& world, const Post& post) const
    {
        const auto* manager = black::AIManager::Get();
        const auto* pool = black::CharacterPool::Get();
        if (!pool || !manager)
            return "missing actor pools";
        const auto living = pool->Active();
        if (living.size() < 3 || pool->Count > living.size() - 3 || !HasRoom(*manager))
            return "reserved for mission actors";
        const auto type = black::AIBrain::FirstEnemy + post.Class;
        if (world.Level != post.Level || !pool->Types[type].Body || !std::ranges::any_of(world.Slots, [&](const black::UnitSlot& slot)
        {
            return slot.Active && slot.State == black::UnitSlot::Ready && slot.Resident == post.Unit && HasModel(world, slot, type);
        }))
            return "inactive unit";
        if (rules.HasLocalPlayer() && world.Local.LifeState == black::Character::Alive)
        {
            const auto& feet = world.Local.Position;
            const auto& view = world.Local.View.Position.Direction;
            // Check the approach even on a placement frame, when the previous view can
            // still be in another room. Also check a current eye leaning around cover.
            const float reach = std::hypot(view[0] - feet[0], view[2] - feet[2]);
            if (!IsScreened({ feet[0], feet[1] + 1.45f, feet[2] }, post) ||
                (reach > .01f && reach < 1.f && !IsScreened(view, post)))
                return "exposed to local player";
        }
        if (!rules.CheckViews([&](const auto& eye)
        {
            return IsScreened(eye, post);
        }))
            return "exposed to team";
        for (const auto body : living)
        {
            if (!body || body->LifeState != black::Character::Alive || body.Get() == &world.Local)
                continue;
            const auto& at = body->Position;
            const auto& point = post.Placement;
            const float x = at[0] - point[0], z = at[2] - point[2];
            if (std::abs(at[1] - point[1]) < 1.9f && x * x + z * z < 1.5f * 1.5f)
                return "occupied";
        }
        return {};
    }

    bool EncounterDirector::IsScreened(const std::array<float, 3>& eye, const Post& post) const
    {
        const auto& point = post.Placement;
        const float x = eye[0] - point[0], z = eye[2] - point[2];
        const float angle = point[3] * std::numbers::pi_v<float> / 180.f;
        const float distance = std::hypot(x, z);
        if (!(distance >= 10.f && x * std::sin(angle) + z * std::cos(angle) > 0.f) || !std::isfinite(distance) || !std::isfinite(eye[1]))
            return false;

        const GPointer<Probe> line(scratch.GetAddress());
        const auto covered = [&](float elevation, float height, float offset)
        {
            line->Eye = { eye[0], eye[1] + elevation, eye[2], 0.f };
            line->Target = { point[0] + z * offset / distance, point[1] + height, point[2] - x * offset / distance, 0.f };
            return black::WorldHit::Trace(GPointer<const black::Vector4>::Of(&line->Eye), GPointer<const black::Vector4>::Of(&line->Target), *black::World::Current, black::WorldHit::Geometry, 0, 0, GPointer<black::WorldHit>::Of(&line->Hit));
        };
        return covered(0.f, 1.45f, 0.f) && covered(.35f, 1.9f, 0.f) &&
               covered(.15f, 1.45f, .44f) && covered(.15f, 1.45f, -.44f) && covered(-.5f, .3f, 0.f);
    }
}
