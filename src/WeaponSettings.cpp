#include <gameplay/WeaponSettings.hpp>

#include <gameplay/InsaneMenu.hpp>
#include <gameplay/IronSights.hpp>
#include <gameplay/WeaponRewards.hpp>

#include <foundry/Runtime.hpp>
#include <foundry/display/FieldOfView.hpp>
#include <foundry/ui/options/OptionCatalog.hpp>
#include <foundry/ui/options/SharedPages.hpp>

#include <cstdint>
#include <format>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gameplay
{
    namespace
    {
        /// A sight in menu order, independent of the title's inventory ordering.
        struct Sight
        {
            std::uint8_t ID;       ///< WeaponInstance::ID.
            std::string_view Key;  ///< Stable key in settings.json.
            std::string_view Name; ///< Weapon name shown in the menu.
            float Travel = 0.f;    ///< Nonzero for sights added to unmagnified weapons.
        };

        /// @note IDs follow BLACK's weapon table at 0x1C9FAF. Silver and suppressed variants share the base ID.
        ///       Omit the WA2000 (ID 2) so BLACK controls both stages of its scope.
        constexpr Sight Weapons[] = {
            { 14, "zoom_glock", "GLOCK 19" },
            { 0, "zoom_dc3_elite", "DC3 ELITE" },
            { 11, "zoom_magnum", ".357 MAGNUM" },
            { 15, "zoom_mp5", "MP5" },
            { 3, "zoom_uzi", "UZI" },
            { 8, "zoom_mac10_elite", "MAC-10 ELITE" },
            { 9, "zoom_p90", "P90" },
            { 5, "zoom_ak47", "AK-47" },
            { 4, "zoom_g36c", "G36C" },
            { 12, "zoom_m16", "M16" },
            { 16, "zoom_m16a2", "M16A2" },
            { 10, "zoom_m249", "M249" },
            { 13, "zoom_remington870", "REMINGTON 870", IronSights::ShotgunZoom },
            { 1, "zoom_spas12", "SPAS-12", IronSights::ShotgunZoom },
            { 6, "zoom_rpg", "RPG" },
            { 7, "zoom_m203", "M203" },
        };

        constexpr auto End = WeaponSettings::FirstWeapon + std::size(Weapons); ///< One past the zoom rows.
        // Store the percentage added to 1x. Negative values select the two non-numeric choices.
        constexpr int Global = -2; ///< Inherit the shared setting.
        constexpr int Off = -1;    ///< Leave the original projection alone.

        /// @return Weapon controls in WeaponSettings::Row order.
        std::vector<foundry::ui::options::ModSetting> Definitions()
        {
            using foundry::ui::options::ModSetting;
            std::vector<ModSetting> rows = {
                ModSetting::Toggle("supersonic_crack", "gameplay-enhancements/supersonic_crack", true),
                ModSetting::Range("crack_volume", "gameplay-enhancements/crack_volume", 100, 0, 200, 10, "%"),
                ModSetting::Toggle("own_bullet_whiz", "gameplay-enhancements/own_bullet_whiz", false),
                ModSetting::Toggle("muzzle_blast", "gameplay-enhancements/muzzle_blast", true),
                ModSetting::Range("muzzle_volume", "gameplay-enhancements/muzzle_volume", 100, 0, 200, 10, "%"),
                ModSetting::Range("weapon_motion", "gameplay-enhancements/weapon_motion", 100, 0, 150, 10, "%"),
                ModSetting::Toggle("silver_textures", "gameplay-enhancements/silver_textures", true),
                ModSetting::Toggle("golden_textures", "gameplay-enhancements/golden_textures", false),
                ModSetting::Toggle("m16a2", "M16A2", true),
                ModSetting::Toggle("infinite_ammo_easy", "$FE_EASY", true),
                ModSetting::Toggle("infinite_ammo_normal", "$FE_NORMAL", true),
                ModSetting::Toggle("infinite_ammo_hard", "$FE_HARD", true),
                ModSetting::Toggle("infinite_ammo_black_ops", "$FE_BLACKOPS", true),
                ModSetting::Toggle("infinite_ammo_insane", std::string(InsaneMenu::CaptionKey), true),
                ModSetting::Toggle("pistol_sights", "gameplay-enhancements/iron_sights", true),
                ModSetting::Range("maximum_zoom", "gameplay-enhancements/maximum_zoom", Off, Off, 100),
            };
            rows.reserve(End);
            for (const auto& sight : Weapons)
                rows.push_back(ModSetting::Range(std::string(sight.Key), std::string(sight.Name), Global, Global, 100));
            return rows;
        }

        /// @param index Position of the setting in the shared page.
        /// @return Whether the current profile can edit this setting.
        bool IsAvailable(std::size_t index) noexcept
        {
            return index < WeaponSettings::Silver || index > WeaponSettings::AmmoInsane ||
                   WeaponRewards::IsUnlocked(black::CampaignProgress::Get(), static_cast<WeaponSettings::Row>(index));
        }

        /// @param value Extra magnification in percent or a special choice.
        /// @return A multiplier or the translation key of the selected mode.
        std::string ZoomText(int value)
        {
            if (value == Global)
                return "gameplay-enhancements/global";
            if (value == Off)
                return "foundry-i18n/off";
            return std::format("{}.{:02}x", 1 + value / 100, value % 100);
        }
    }

    WeaponSettings::WeaponSettings(foundry::ModContext& context) :
        Page(context, Definitions(), [this](std::size_t index)
    {
        if ((index == Silver || index == Golden) && Page.IsEnabled(index))
        {
            const auto other = index == Silver ? Golden : Silver;
            if (Page.IsEnabled(other))
                Page.Set(other, 0);
        }
        if (index >= MaximumZoom)
            ApplyZoom();
    }, { .Describe = [this](std::size_t index)
    {
        if (!IsAvailable(index))
            return std::string("foundry-i18n/off");
        return index >= MaximumZoom ? ZoomText(Page.Value(index)) : std::string();
    },
         .Available = IsAvailable })
    {
        using namespace foundry::ui::options;
        // A manually edited file may enable both. The explicit opt-in wins.
        if (Page.IsEnabled(Golden) && Page.IsEnabled(Silver))
            Page.Set(Silver, 0);
        auto link = Page.MakeLink("gameplay-enhancements/aim_down_sights", Sights, End);
        link.GetLinked()->Actions[static_cast<std::size_t>(OptionCommand::Defaults)] = { "foundry-display/defaults", {}, [this]
        {
            Page.Restore(Sights, End);
            return true;
        } };
        const auto& display = pages::Interface;
        foundry::GetRuntime().GetOptions().Page(display.ID, std::string(display.Title), display.Order)->Add(std::move(link), 800);
        ApplyZoom();
    }

    WeaponSettings::~WeaponSettings()
    {
        for (const auto& sight : Weapons)
            foundry::display::SetAimZoom(sight.ID, {});
    }

    void WeaponSettings::ApplyZoom() const noexcept
    {
        const int shared = Page.Value(MaximumZoom);
        std::size_t row = FirstWeapon;
        for (const auto& sight : Weapons)
        {
            const int setting = Page.Value(row++);
            const int value = setting == Global ? shared : setting;
            const float maximum = value == Off ? 0.f : 1.f + static_cast<float>(value) * .01f;
            foundry::display::SetAimZoom(sight.ID, { maximum, sight.Travel });
        }
    }
}
