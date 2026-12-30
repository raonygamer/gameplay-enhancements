#include <gameplay/encounters/Veblensk.hpp>

#include <gameplay/InsaneRun.hpp>
#include <gameplay/encounters/Museum.hpp>

#include <foundry/Logger.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/assets/Loader.hpp>
#include <foundry/black/Character.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/MissionObjects.hpp>
#include <foundry/black/Weapon.hpp>

#include <bjit/hook/Manager.hpp>

#include <algorithm>
#include <array>

namespace gameplay::encounters
{
    /// The rifle drop site.
    namespace
    {
        using foundry::GPointer;

        /// Soldier's call to PickupManager::DropWeapon.
        constexpr std::array Sites = {
            foundry::game::CodeSite{ { 0x001E7213 }, "E8 ? ? ? ? 8A 86 C4 02 00 00 84 C0 74 08 3C 03 0F 85 ? ? ? ? 8B" }
        };

    }

    bool Veblensk::Supported(const foundry::game::CodeSearch& code)
    {
        return black::CharacterPool::Create && black::World::Current && foundry::game::Present(code, "veblensk", Sites);
    }

    Veblensk::Veblensk(foundry::HookGroup& hooks, const InsaneRun& insane) :
        run(insane)
    {
        using namespace foundry::script;
        auto& events = foundry::GetRuntime().GetEvents();
        preparing = events.Subscribe<Preparing>([this](Preparing& event)
        {
            const auto location = event.Location;
            if (location.Level == 0 && location.Stage == 1 && location.Number == 1 && run.IsActive() && Prepare(event))
                ready.store(location.Load);
        });
        changed = events.Subscribe<UnitChanged>([this](const UnitChanged& event)
        {
            if (event.State == Phase::Released)
            {
                auto load = event.Location.Load;
                ready.compare_exchange_strong(load, 0);
            }
        });
        // 0x1B26A0 passes the script definition in ECX. Override the class default before BLACK builds
        // the gun, its firing behaviour, sound and dropped item. Other soldiers of the same type are unaffected.
        hooks.HookFunction(black::CharacterPool::Create, [this](auto& original, GPointer<black::ScriptObject> source, GPointer<std::uint32_t> context, std::uint32_t type, std::uint32_t group, std::uint32_t orderLow, std::uint32_t orderHigh, GPointer<black::CharacterStart> start, std::uint64_t weapon, auto... rest)
        {
            const auto* world = black::World::Get();
            if (ready && source && type >= black::AIBrain::FirstEnemy && world && !world->Level && run.IsActive())
                if (const auto replacement = Museum::Armament(source->Key))
                    weapon = replacement;
            return original(source, context, type, group, orderLow, orderHigh, start, weapon, rest...);
        });
        hooks.HookInstruction(Sites[0].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const GPointer<const black::Character> soldier(cpu.GetRegister(bjit::guest::Register::ESI));
            const auto* world = black::World::Get();
            if (!ready || !world || world->Level || !run.IsActive() || !soldier || !soldier->Carried.Weapon ||
                !soldier->Carried.Weapon->Definition || !Museum::AtWindow(soldier->Carried.Weapon->Definition->Name, soldier->Position))
                return;
            // Release the rifle just outside the angled sill. BLACK takes the pose and linear velocity
            // in arguments one and two, and retains ownership of the single physical pickup.
            const GPointer<black::CameraMatrix> pose(cpu.GetStackValue(1));
            const GPointer<black::CameraAxis> velocity(cpu.GetStackValue(2));
            if (!pose || !velocity)
                return;
            pose->Position.Direction = { -20.33f, 3.13f, 33.7f };
            velocity->Direction = { 0.65f, 0.25f, 1.3f };
        });
    }

    bool Veblensk::Prepare(foundry::script::Preparing& event)
    {
        auto& assets = foundry::GetRuntime().GetAssets();
        for (const auto gun : { Museum::Rifle, Museum::Revolver, Museum::Shotgun, Museum::MachinePistol })
        {
            if (!assets.RequireWeapon(gun))
            {
                foundry::Logger::Warn("veblensk: incomplete equipment {}", black::ResourceKey::Decode(gun));
                return false;
            }
        }
        constexpr foundry::assets::Source Gulag = { 8 };
        std::array<std::uint32_t, Museum::Wave.size()> cast;
        std::ranges::transform(Museum::Wave, cast.begin(), [](const Museum::Arrival& arrival)
        {
            return arrival.GetCharacterType();
        });
        if (!assets.RequireCharacters(event, Gulag, cast))
        {
            foundry::Logger::Warn("veblensk: incomplete museum cast");
            return false;
        }
        if (const auto result = Museum::Install(event.Script); !result)
        {
            foundry::Logger::Warn("veblensk: museum wave omitted: {}", result.error());
            return false;
        }
        foundry::Logger::Info("veblensk: museum wave registered, {} arrivals", Museum::Wave.size());
        return true;
    }
}
