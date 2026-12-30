#include <gameplay/WeaponRewards.hpp>

#include <gameplay/InsaneRun.hpp>
#include <gameplay/WeaponMaterials.hpp>
#include <gameplay/network/CampaignRules.hpp>

#include <foundry/GAllocator.hpp>
#include <foundry/Logger.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/ui/options/OptionCatalog.hpp>
#include <foundry/ui/options/SharedPages.hpp>

#include <bjit/hook/Manager.hpp>

#include <string>
#include <utility>

namespace gameplay
{
    namespace
    {
        /// Locations where BLACK loads a mission, constructs weapon resources or supplies rounds.
        enum Site : std::size_t
        {
            Poll,        ///< Stage 13 can yield before any loadout side effects.
            Yield,       ///< World::Load returns false with the current stage intact.
            Load,        ///< EBP holds the world after campaign reward checks.
            Equip,       ///< EAX holds the weapon definition before mode construction.
            Guns,        ///< CH in the initial weapon set key.
            BonusSet,    ///< AL selects an additional bundle.
            Models,      ///< AH in the models key.
            Key,         ///< CH in the common weapon key builder.
            FirstPerson, ///< CH in the first-person key.
            SilverModel, ///< CL selects a first-person silver replacement.
            Release,     ///< CH in the matching resource release key.
            Fired,       ///< CL selects the shot refill path.
            Empty,       ///< AL selects the empty-magazine refill path.
            Reload,      ///< ECX holds the primary mode before a manual reload.
            Count,
        };

        /// @param game Current native game state.
        /// @param world World BLACK is creating.
        /// @return Native mission identity, excluding the streaming unit.
        network::Mission Destination(const black::Game& game, const black::World& world) noexcept
        {
            return { world.Level, static_cast<std::uint8_t>(game.Difficulty) };
        }

        /// @param value Register containing a resource key or a branch input.
        /// @param high Whether to change the second byte rather than the low byte.
        /// @param enabled Whether the resource or branch should be selected.
        void SetByte(std::uint32_t& value, bool high, bool enabled) noexcept
        {
            const unsigned shift = high ? 8 : 0;
            value = (value & ~(0xFFu << shift)) | (static_cast<unsigned>(enabled) << shift);
        }
    }

    /// @note The loader polls at 0x1EE162 before entering step 14. BLACK reads World + 0x5CB0
    ///       both for ammunition and for resource keys. Leave it as the campaign reserve decision for
    ///       the HUD, inventory and game observers. Select the finish only where BLACK builds or releases
    ///       a weapon resource, immediately after its byte load.
    constinit const std::array<foundry::game::CodeSite, 14> WeaponRewards::Sites = { {
        { { 0x001EE162 }, "8B 35 ? ? ? ? E8 ? ? ? ? 84 C0 0F 84 ? ? ? ? C7 85 E0 5A 00 00 0E 00 00 00" },
        { { 0x001EDF95 }, "32 C0 5F 5E 5D 5B 81 C4 38 02 00 00 C2 04 00" },
        { { 0x001EE1FF }, "33 C9 8A AD B0 5C 00 00 66 0F BE D2 BF 0C 00 00 00" },
        { { 0x001CA054 }, "89 86 EC 00 00 00 E8 ? ? ? ? 68 ? ? ? ? BA 0B 00 00 00" },
        { { 0x001EE207 }, "66 0F BE D2 BF 0C 00 00 00 0B CA 8B 15 ? ? ? ?" },
        { { 0x001EE233 }, "84 C0 74 17 66 A1 ? ? ? ? 8A 0D ? ? ? ?" },
        { { 0x001EE2F4 }, "BF 0C 00 00 00 0B C1 8B F0 E8 ? ? ? ? 85 C0" },
        { { 0x001B739F }, "0B CA 66 8B C1 C3 CC CC CC CC CC CC" },
        { { 0x001D37B8 }, "0B CA 8B F9 8B 0D ? ? ? ? 33 C0 8D 91 18 0D 00 00" },
        { { 0x001D4F49 }, "84 C9 74 0F 53 56 E8 ? ? ? ? 8B E8 89 54 24" },
        { { 0x001EBE89 }, "33 FF 0B C8 8B F1 33 C0 8B CA 83 79 F8 0C 75 05" },
        { { 0x001EFC0F }, "8A 8A B0 5C 00 00 84 C9 74 11 8B 48 64 8B 95 FC" },
        { { 0x001EFCDF }, "8A 82 B0 5C 00 00 84 C0 74 09 66 8B 41 60 66 89 06" },
        { { 0x001EF4D1 }, "8B B5 FC 00 00 00 66 83 3C 56 00 76 1A 0F BF 40 18" },
    } };

    static_assert(Site::Count == std::tuple_size_v<decltype(WeaponRewards::Sites)>);

    WeaponRewards::WeaponRewards(foundry::HookGroup& hooks, WeaponSettings& settings, InsaneRun* run, WeaponMaterials* materials, network::CampaignRules& campaign) :
        options(settings),
        rules(campaign)
    {
        using bjit::guest::Register;
        using namespace foundry::ui::options;
        const auto& shared = pages::Gameplay;
        const auto page = foundry::GetRuntime().GetOptions().Page(shared.ID, std::string(shared.Title), shared.Order);
        page->Add(settings.Page.MakeRow(WeaponSettings::Silver), 100);
        if (run && materials)
            page->Add(settings.Page.MakeRow(WeaponSettings::Golden), 105);
        const auto end = run ? WeaponSettings::Sights : WeaponSettings::AmmoInsane;
        auto link = settings.Page.MakeLink("gameplay-enhancements/infinite_ammo", WeaponSettings::AmmoEasy, end);
        link.GetLinked()->Actions[static_cast<std::size_t>(OptionCommand::Defaults)] = { "foundry-display/defaults", {}, [&settings, end]
        {
            settings.Page.Restore(WeaponSettings::AmmoEasy, end);
            return true;
        } };
        page->Add(std::move(link), 110);
        page->Add(settings.Page.MakeRow(WeaponSettings::M16A2), 120);

        hooks.HookInstruction(Sites[Poll].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<const black::World> world(cpu.GetRegister(Register::EBP));
            const auto* game = black::Game::Get();
            if (rules.IsGuest() && world && game && !rules.Prepare(Destination(*game, *world), network::CampaignRules::Clock::now()))
                cpu.ContinueAt(Sites[Yield].Address);
        });
        hooks.HookInstruction(Sites[Load].Address, [this, run, materials](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<black::World> world(cpu.GetRegister(Register::EBP));
            const auto* game = black::Game::Get();
            loadout.reset();
            if (!game)
                return;
            const auto mission = Destination(*game, *world);
            const auto host = rules.Commit(mission);
            if (host && run)
                run->Join(mission.Level, host->Weapons == network::Finish::Insane);
            if (host)
                world->BonusM16A2 = host->Bonus;
            else if (!options.Page.IsEnabled(WeaponSettings::M16A2))
                world->BonusM16A2 = 0;

            const bool awarded = world->SilverWeapons != 0;
            original.store(awarded, std::memory_order_relaxed);
            const bool insane = run && run->IsActive();
            const auto row = awarded ? AmmoRow(game->Difficulty, insane) : std::nullopt;
            const auto* profile = black::CampaignProgress::Get();
            const bool unlocked = row && IsUnlocked(profile, *row);
            ammo.store(unlocked ? static_cast<std::size_t>(*row) : Locked, std::memory_order_relaxed);

            auto finish = network::Finish::Standard;
            if (host)
                finish = host->Weapons;
            else if (insane)
                finish = network::Finish::Insane;
            else if (run && profile && game->Difficulty < black::DifficultyCount && options.Page.IsEnabled(WeaponSettings::Golden) && ClearedInsane(*profile, run->ReadMissions()))
                finish = network::Finish::Gold;
            else if (unlocked && options.Page.IsEnabled(WeaponSettings::Silver))
                finish = network::Finish::Silver;

            auto mode = Gold::Off;
            if (finish == network::Finish::Insane)
                mode = Gold::Everyone;
            else if (finish == network::Finish::Gold)
                mode = Gold::Player;
            SelectWeapons(mode);
            const bool useSilver = finish == network::Finish::Silver;
            silver.store(useSilver, std::memory_order_relaxed);
            if (materials)
            {
                const auto fallback = useSilver ? WeaponFinish::Silver : WeaponFinish::Standard;
                materials->Select(mode == Gold::Off ? fallback : WeaponFinish::Gold, mode == Gold::Everyone);
            }
            loadout = network::Loadout{ mission, finish, world->BonusM16A2 != 0, host ? host->Unlimited : HasLocalInfiniteAmmo() };
        });

        // Capture the final starting weapon after all campaign selections have run.
        hooks.HookInstruction(Sites[Guns].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<black::World> world(cpu.GetRegister(Register::EBP));
            if (!loadout || !world)
                return;
            loadout->Bonus = world->BonusM16A2 != 0;
            world->SilverWeapons = loadout->Unlimited;
            constexpr std::array Names = { "standard", "silver", "gold", "insane" };
            foundry::Logger::Info("gameplay: {} loadout level={} finish={} m16a2={} unlimited={}", rules.IsGuest() ? "guest" : "local", loadout->Destination.Level, Names[static_cast<unsigned>(loadout->Weapons)], loadout->Bonus, loadout->Unlimited);
            SetByte(cpu.GetRegister(Register::ECX), true, silver.load(std::memory_order_relaxed));
        });
        const auto resource = [&](Site site, Register reg, bool high)
        {
            hooks.HookInstruction(Sites[site].Address, [this, reg, high](bjit::hook::InstructionContext& cpu)
            {
                SetByte(cpu.GetRegister(reg), high, silver.load(std::memory_order_relaxed));
            });
        };
        resource(BonusSet, Register::EAX, false);
        resource(Models, Register::EAX, true);
        resource(Key, Register::ECX, true);
        resource(FirstPerson, Register::ECX, true);
        resource(SilverModel, Register::ECX, false);
        resource(Release, Register::ECX, true);

        // Keep the native test and any server override at that test. Only replace the preceding
        // byte read for non-player entitlement or a reserve which already exceeds one magazine.
        const auto protect = [&](Site site, Register reg)
        {
            hooks.HookInstruction(Sites[site].Address, [this, site, reg](bjit::hook::InstructionContext& cpu)
            {
                const foundry::GPointer<const black::WeaponInstance> weapon(cpu.GetRegister(Register::EBP));
                if (!weapon || !weapon->Owner)
                    return;
                const bool player = weapon->Owner->Type == black::Character::Player;
                if (player && weapon->Optics && NeedsRefill(weapon->Owner->Carried, *weapon->Optics))
                    return;
                SetByte(cpu.GetRegister(reg), false, !player && original.load(std::memory_order_relaxed));
                cpu.ContinueAt(Sites[site].Address + 6);
            });
        };
        protect(Fired, Register::ECX);
        protect(Empty, Register::EAX);

        // A solo player can enable ammunition after the last shot and reload before firing again.
        // Online, only the server may credit rounds on a manual reload.
        hooks.HookInstruction(Sites[Reload].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            if (rules.IsGuest() || rules.IsHost() || !HasLocalInfiniteAmmo())
                return;
            const foundry::GPointer<black::WeaponInstance> weapon(cpu.GetRegister(Register::EBP));
            const foundry::GPointer<const black::WeaponOptics> mode(cpu.GetRegister(Register::ECX));
            if (!weapon || !weapon->Owner || weapon->Owner->Type != black::Character::Player || !mode || !weapon->Primary)
                return;
            auto& carried = weapon->Owner->Carried;
            if (weapon->Primary->Rounds < mode->MagazineSize && NeedsRefill(carried, *mode))
            {
                carried.Ammo[mode->AmmoKind] = static_cast<std::uint16_t>(mode->MagazineSize);
                weapon->Empty = 0;
            }
        });

        // Outside INSANE the HUD and player use the selected table. Give AI instances their original
        // definition before BLACK constructs the two fire modes at 0x1C9AE0.
        hooks.HookInstruction(Sites[Equip].Address, [this, materials](bjit::hook::InstructionContext& cpu)
        {
            if (gold == Gold::Off)
                return;
            const foundry::GPointer<black::WeaponInstance> weapon(cpu.GetRegister(Register::ESI));
            if (!weapon || !weapon->Owner)
                return;
            if (weapon->Owner->Type == black::Character::Player)
            {
                if (materials && weapon->Definition)
                    materials->Equip(weapon->Definition->Name);
                return;
            }
            if (gold != Gold::Player || weapon->ID >= standard->Count)
                return;
            weapon->Definition = standard->Definitions + weapon->ID;
            cpu.GetRegister(Register::EAX) = weapon->Definition->Optics.GetAddress();
        });
    }

    void WeaponRewards::Update()
    {
        const auto* game = black::Game::Get();
        auto* world = black::World::Get();
        const bool active = loadout && game && game->IsInMission() && world && world->LoadState == black::UnitSlot::Ready &&
                            loadout->Destination == Destination(*game, *world);
        if (active && !rules.IsGuest())
            loadout->Unlimited = HasLocalInfiniteAmmo();
        if (rules.IsGuest() || rules.IsHost())
        {
            const auto policy = rules.Update(active ? loadout : std::nullopt, network::CampaignRules::Clock::now());
            if (active && policy)
                loadout->Unlimited = *policy;
        }
        if (active && world->SilverWeapons != loadout->Unlimited)
            world->SilverWeapons = loadout->Unlimited;
    }

    void WeaponRewards::SelectWeapons(Gold mode)
    {
        // SetDefault (0x1B792C), the HUD clamp (0x134D36) and the magazine gauge (0x12D919)
        // all read the table directly. Switch it once before loadout creation, never in a frame hook.
        gold = Gold::Off;
        auto* database = black::WeaponDatabase::Current ? black::WeaponDatabase::Get() : nullptr;
        if (!database || !database->Table)
            return;
        if (upgraded && database->Table.Get() == &upgraded->Table)
            database->Table = standard;
        if (mode == Gold::Off || !database->Table->Definitions || database->Table->Count != WeaponCount)
            return;
        if (!upgraded)
        {
            // BLACK reads vectors from every settings record with movaps (0x176D0E).
            constexpr std::uint32_t Mask = alignof(GoldTable) - 1;
            const auto storage = foundry::GAllocator::Allocate<std::byte>(sizeof(GoldTable) + Mask);
            if (!storage)
                return;
            upgraded = (storage + ((0u - storage.GetAddress()) & Mask)).As<GoldTable>();
        }
        standard = database->Table;
        upgraded->Table = *standard;
        upgraded->Table.Definitions = foundry::GPointer<const black::WeaponDefinition>::Of(upgraded->Definitions.data());
        for (std::size_t index = 0; index < upgraded->Definitions.size(); ++index)
        {
            auto& weapon = upgraded->Definitions[index];
            weapon = standard->Definitions[index];
            if (!weapon.Optics || !HasBonus(mode, true, weapon.Name))
                continue;
            auto& settings = upgraded->Settings[index];
            settings = *weapon.Optics;
            ApplyGold(settings);
            weapon.Optics = foundry::GPointer<const black::WeaponOptics>::Of(&settings);
        }
        database->Table = foundry::GPointer<const black::WeaponTable>::Of(&upgraded->Table);
        gold = mode;
    }

    bool WeaponRewards::HasLocalInfiniteAmmo() const noexcept
    {
        const auto row = ammo.load(std::memory_order_relaxed);
        return row != Locked && options.Page.IsEnabled(row);
    }
}
