#include <gameplay/WeaponRewards.hpp>

#include <gameplay/InsaneRun.hpp>
#include <gameplay/WeaponMaterials.hpp>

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
            Reload,  ///< ECX holds the primary mode's settings before the reserve check.
        };
    }

    /// @note 0x1EE1FF follows BLACK's two reward decisions. 0x1EFC15 and 0x1EFCE5 refill the weapon's
    ///       reserve through the instance in EBP. 0x12CEF0 and 0x13A94D select the HUD sentinel of 999.
    constinit const std::array<foundry::game::CodeSite, 6> WeaponRewards::Sites = { {
        { { 0x001EE1FF }, "33 C9 8A AD B0 5C 00 00 66 0F BE D2 BF 0C 00 00 00" },
        { { 0x001EFC15 }, "84 C9 74 11 8B 48 64 8B 95 FC 00 00 00 66 8B 40 60" },
        { { 0x001EFCE5 }, "84 C0 74 09 66 8B 41 60 66 89 06 EB 14" },
        { { 0x0012CEF0 }, "84 D2 74 05 B8 E7 03 00 00 3D E7 03 00 00" },
        { { 0x0013A94D }, "84 C0 74 07 B9 E7 03 00 00 EB 3C 0F BE 87 40 01 00 00" },
        { { 0x001EF4D7 }, "66 83 3C 56 00 76 1A 0F BF 40 18 3B 41 60" },
    } };

    WeaponRewards::WeaponRewards(foundry::HookGroup& hooks, WeaponSettings& settings, const InsaneRun* run, WeaponMaterials* materials) :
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

        hooks.HookInstruction(Sites[Load].Address, [this, run, materials](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<black::World> world(cpu.GetRegister(Register::EBP));
            const bool awarded = world->SilverWeapons != 0;
            original.store(awarded, std::memory_order_relaxed);
            // Cache the entitlement at mission load. Live switches never write back to the campaign.
            const auto* game = black::Game::Get();
            const bool insane = run && run->IsActive();
            const auto row = awarded && game ? AmmoRow(game->Difficulty, insane) : std::nullopt;
            const auto* campaign = black::CampaignProgress::Get();
            const bool unlocked = row && IsUnlocked(campaign, *row);
            ammo.store(unlocked ? static_cast<std::size_t>(*row) : Locked, std::memory_order_relaxed);
            // Gold never requests the title's silver set. Unmodified weapons therefore stay standard.
            const bool silver = unlocked && options.Page.IsEnabled(WeaponSettings::Silver);
            world->SilverWeapons = silver;
            if (materials)
            {
                auto finish = silver ? WeaponFinish::Silver : WeaponFinish::Standard;
                if (run && campaign && game && game->Difficulty < black::DifficultyCount && options.Page.IsEnabled(WeaponSettings::Golden) &&
                    CanUseGold(*campaign, run->ReadMissions(), insane))
                    finish = WeaponFinish::Gold;
                materials->Select(finish);
            }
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

    bool WeaponRewards::HasInfiniteAmmo() const noexcept
    {
        const auto row = ammo.load(std::memory_order_relaxed);
        return row != Locked && options.Page.IsEnabled(row);
    }
}
