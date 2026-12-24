#include <gameplay/WeaponRewards.hpp>

#include <gameplay/InsaneRun.hpp>
#include <gameplay/WeaponMaterials.hpp>
#include <gameplay/multiplayer/CampaignRules.hpp>

#include <foundry/GAllocator.hpp>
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
        /// @note Fired through Refresh test only the low byte after reading World::SilverWeapons.
        enum Site : std::size_t
        {
            Load,    ///< EBP holds the world just before the loader constructs the guns key.
            Fired,   ///< CL selects replenishment after the magazine loses a round.
            Empty,   ///< AL selects a refill on an empty weapon.
            Counter, ///< DL controls the reserve count in the HUD.
            Refresh, ///< AL selects the HUD's unlimited reserve value on update.
            Equip,   ///< EAX holds the definition's settings before the instance in ESI constructs its modes.
            Reload,  ///< ECX holds the primary mode's settings before the reserve check.
        };
    }

    /// @note 0x1EE1FF follows BLACK's two reward decisions. 0x1EFC15 and 0x1EFCE5 refill the weapon's
    ///       reserve through the instance in EBP. 0x12CEF0 and 0x13A94D select the HUD sentinel of 999.
    constinit const std::array<foundry::game::CodeSite, 7> WeaponRewards::Sites = { {
        { { 0x001EE1FF }, "33 C9 8A AD B0 5C 00 00 66 0F BE D2 BF 0C 00 00 00" },
        { { 0x001EFC15 }, "84 C9 74 11 8B 48 64 8B 95 FC 00 00 00 66 8B 40 60" },
        { { 0x001EFCE5 }, "84 C0 74 09 66 8B 41 60 66 89 06 EB 14" },
        { { 0x0012CEF0 }, "84 D2 74 05 B8 E7 03 00 00 3D E7 03 00 00" },
        { { 0x0013A94D }, "84 C0 74 07 B9 E7 03 00 00 EB 3C 0F BE 87 40 01 00 00" },
        { { 0x001CA054 }, "89 86 EC 00 00 00 E8 ? ? ? ? 68 ? ? ? ? BA 0B 00 00 00" },
        { { 0x001EF4D7 }, "66 83 3C 56 00 76 1A 0F BF 40 18 3B 41 60" },
    } };

    WeaponRewards::WeaponRewards(foundry::HookGroup& hooks, WeaponSettings& settings, InsaneRun* run, WeaponMaterials* materials, const network::CampaignRules& rules) :
        options(settings)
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

        hooks.HookInstruction(Sites[Load].Address, [this, run, materials, &rules](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<black::World> world(cpu.GetRegister(Register::EBP));
            if (!options.Page.IsEnabled(WeaponSettings::M16A2))
                world->BonusM16A2 = 0;
            const bool awarded = world->SilverWeapons != 0;
            original.store(awarded, std::memory_order_relaxed);
            // Cache the entitlement at mission load. Live switches never write back to the campaign.
            const auto* game = black::Game::Get();
            const auto host = game ? rules.GetLoadout(game->Level, game->Difficulty) : std::nullopt;
            if (host && run)
                run->Join(game->Level, host->Insane);
            const bool insane = run && run->IsActive();
            const auto row = awarded && game ? AmmoRow(game->Difficulty, insane) : std::nullopt;
            const auto* campaign = black::CampaignProgress::Get();
            const bool unlocked = row && IsUnlocked(campaign, *row);
            ammo.store(unlocked ? static_cast<std::size_t>(*row) : Locked, std::memory_order_relaxed);
            // INSANE takes priority over both saved finishes without changing either preference.
            auto mode = insane ? Gold::Everyone : Gold::Off;
            if (host)
            {
                if (host->Gold)
                    mode = Gold::Player;
            }
            else if (!insane && run && materials && campaign && game && game->Difficulty < black::DifficultyCount && options.Page.IsEnabled(WeaponSettings::Golden) && ClearedInsane(*campaign, run->ReadMissions()))
                mode = Gold::Player;
            SelectWeapons(mode);
            const bool silver = host ? host->Silver : mode == Gold::Off && unlocked && options.Page.IsEnabled(WeaponSettings::Silver);
            world->SilverWeapons = silver;
            if (materials)
            {
                const auto fallback = silver ? WeaponFinish::Silver : WeaponFinish::Standard;
                materials->Select(mode == Gold::Off ? fallback : WeaponFinish::Gold, insane);
            }
        });

        // Outside INSANE the HUD and player use the selected table. Give AI instances their original
        // definition before BLACK constructs the two fire modes at 0x1C9AE0.
        hooks.HookInstruction(Sites[Equip].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            if (gold != Gold::Player)
                return;
            const foundry::GPointer<black::WeaponInstance> weapon(cpu.GetRegister(Register::ESI));
            if (!weapon->Owner || weapon->Owner->Type == black::Character::Player || weapon->ID >= standard->Count)
                return;
            weapon->Definition = standard->Definitions + weapon->ID;
            cpu.GetRegister(Register::EAX) = weapon->Definition->Optics.GetAddress();
        });

        const auto decision = [this, &hooks](Site site, Register reg)
        {
            hooks.HookInstruction(Sites[site].Address, [this, site, reg](bjit::hook::InstructionContext& cpu)
            {
                bool unlimited;
                if (site == Fired || site == Empty)
                {
                    const foundry::GPointer<const black::WeaponInstance> weapon(cpu.GetRegister(Register::EBP));
                    const auto owner = weapon->Owner;
                    if (owner && owner->Type == black::Character::Player)
                        unlimited = HasInfiniteAmmo() && weapon->Optics && NeedsRefill(owner->Carried, *weapon->Optics);
                    else
                        unlimited = original.load(std::memory_order_relaxed);
                }
                else
                    unlimited = HasInfiniteAmmo();
                auto& value = cpu.GetRegister(reg);
                value = (value & ~0xFFu) | static_cast<std::uint32_t>(unlimited);
            });
        };
        decision(Fired, Register::ECX);
        decision(Empty, Register::EAX);
        decision(Counter, Register::EDX);
        decision(Refresh, Register::EAX);

        // When enabled after the last shot, a manual reload can precede either fire-time refill.
        hooks.HookInstruction(Sites[Reload].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<black::WeaponInstance> weapon(cpu.GetRegister(Register::EBP));
            const auto owner = weapon->Owner;
            if (!owner || owner->Type != black::Character::Player || !HasInfiniteAmmo())
                return;
            const foundry::GPointer<const black::WeaponOptics> mode(cpu.GetRegister(Register::ECX));
            auto& inventory = owner->Carried;
            if (weapon->Primary->Rounds < mode->MagazineSize && NeedsRefill(inventory, *mode))
            {
                inventory.Ammo[mode->AmmoKind] = static_cast<std::uint16_t>(mode->MagazineSize);
                weapon->Empty = 0;
            }
        });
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

    void WeaponRewards::SetSessionAmmo(std::optional<bool> rule) noexcept
    {
        sessionAmmo.store(rule ? static_cast<int>(*rule) : -1, std::memory_order_relaxed);
    }

    bool WeaponRewards::HasInfiniteAmmo() const noexcept
    {
        const int active = sessionAmmo.load(std::memory_order_relaxed);
        return active < 0 ? HasLocalInfiniteAmmo() : active != 0;
    }

    bool WeaponRewards::HasLocalInfiniteAmmo() const noexcept
    {
        const auto row = ammo.load(std::memory_order_relaxed);
        return row != Locked && options.Page.IsEnabled(row);
    }
}
