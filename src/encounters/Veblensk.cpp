#include <gameplay/encounters/Veblensk.hpp>

#include <gameplay/InsaneRun.hpp>
#include <gameplay/encounters/Museum.hpp>
#include <gameplay/encounters/Soldiers.hpp>

#include <foundry/Logger.hpp>
#include <foundry/Runner.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/Character.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/MissionObjects.hpp>
#include <foundry/black/Sound.hpp>
#include <foundry/black/Weapon.hpp>
#include <foundry/debug/MissionTools.hpp>

#include <bjit/hook/Manager.hpp>
#include <runner/Disc.hpp>

#include <cstring>
#include <utility>

namespace gameplay::encounters
{
    namespace
    {
        using foundry::GPointer;

        /// Stage allocation and the soldier's call to PickupManager::DropWeapon, respectively.
        constexpr std::array Sites = {
            foundry::game::CodeSite{ { 0x001DAF43 }, "8B 4B 34 8B 53 1C 8B 43 30 51 8B 4B 18 52 8B 53 10 50 8B 42 04" },
            foundry::game::CodeSite{ { 0x001E7213 }, "E8 ? ? ? ? 8A 86 C4 02 00 00 84 C0 74 08 3C 03 0F 85 ? ? ? ? 8B" }
        };

        /// Prevent the supplementary dictionaries from occupying a stage binding or replacing another unit's textures.
        struct Bindings
        {
            black::Dictionaries& Active; ///< Resource manager's binding tables.
            black::Dictionaries Saved;   ///< Original bindings for the resident level.

            /// Restores the current level even if the guest leaves relocation early.
            ~Bindings()
            {
                Active = Saved;
            }
        };
    }

    /// One title allocation, followed by the fortress's character resources at a 128-byte boundary.
    struct alignas(128) Veblensk::Resources
    {
        Museum Attack;                           ///< Relocated script table and the extra spawn definitions.
        Soldiers Cast;                           ///< Combined model dictionaries.
        GPointer<black::CharacterModels> Models; ///< Relocated source package.
    };

    bool Veblensk::Supported(const foundry::game::CodeSearch& code)
    {
        return black::CharacterModels::Relocate && black::CharacterModels::TypeKeys && black::Kernel::MmAllocateContiguousMemory &&
               black::CharacterPool::Create && black::World::Current && black::StringTable::Current && foundry::GetRunner().Disc &&
               foundry::game::Present(code, "veblensk", Sites);
    }

    Veblensk::Veblensk(foundry::HookGroup& hooks, const InsaneRun& insane) :
        run(insane)
    {
        // EBX still owns both relocated packages. Do not publish the script until its actors are usable.
        hooks.HookInstruction(Sites[0].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const GPointer<black::UnitSlot> slot(cpu.GetRegister(bjit::guest::Register::EBX));
            const auto* world = black::World::Get();
            ready = world && !world->Level && slot && slot->Stage && run.IsActive() && Prepare(*slot->Stage);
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
        hooks.HookInstruction(Sites[1].Address, [this](bjit::hook::InstructionContext& cpu)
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

    bool Veblensk::Load()
    {
        if (resources)
            return true;
        const GPointer<black::Resources> manager(*black::StringTable::Current);
        if (!manager)
            return false;
        const auto bytes = foundry::GetRunner().Disc->ReadFile("levels/level_08/stg_0001/StLevel.bin");
        if (bytes.size() < sizeof(black::GunSoundTable) || bytes.size() > 4 * 1024 * 1024)
            return false;
        black::GunSoundTable header;
        std::memcpy(&header, bytes.data(), sizeof(header));
        const auto offset = header.Characters.GetAddress();
        if (header.Version != 10 || offset < sizeof(header) || (offset & 127) || offset > bytes.size() - sizeof(black::CharacterModels))
            return false;
        const auto length = static_cast<std::uint32_t>(bytes.size() - offset);
        const auto storage = black::Kernel::MmAllocateContiguousMemory(sizeof(Resources) + length);
        if (!storage)
            return false;
        const auto models = (storage + sizeof(Resources)).As<black::CharacterModels>();
        std::memcpy(models.Get(), bytes.data() + offset, length);
        const Bindings scope = { manager->Models, std::exchange(manager->Models, {}) };
        black::CharacterModels::Relocate(models);
        resources = storage.As<Resources>();
        resources->Models = models;
        return true;
    }

    bool Veblensk::Prepare(black::StageData& stage)
    {
        if (!stage.Spawn || !stage.Models || !Load())
            return false;
        const auto script = stage.Spawn.As<black::StageScript>();
        auto amended = *script;
        if (!resources->Attack.Install(amended))
            return false;
        auto& supply = foundry::GetRuntime().GetMissionTools().GetWeapons();
        for (const auto gun : { Museum::Rifle, Museum::Revolver, Museum::Shotgun, Museum::MachinePistol })
        {
            if (!supply.Require(gun))
            {
                foundry::Logger::Warn("veblensk: incomplete equipment {}", black::ResourceKey::Decode(gun));
                return false;
            }
        }
        if (!resources->Cast.Install(*resources->Models, *stage.Models))
        {
            foundry::Logger::Warn("veblensk: missing soldiers");
            return false;
        }
        *script = amended;
        foundry::Logger::Info("veblensk: museum wave registered, {} spawns", script->Spawns);
        return true;
    }
}
