#include <gameplay/WeaponSettings.hpp>

#include <gameplay/IronSights.hpp>

#include <foundry/Runtime.hpp>
#include <foundry/black/FrontEnd.hpp>
#include <foundry/display/FieldOfView.hpp>
#include <foundry/game/CodeSite.hpp>
#include <foundry/ui/options/OptionCatalog.hpp>
#include <foundry/ui/options/SharedPages.hpp>

#include <bjit/hook/Manager.hpp>

#include <algorithm>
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

        constexpr std::uint8_t WA2000 = 2; ///< The only scope with two stages.

        /// @note IDs follow BLACK's weapon table at 0x1C9FAF. Silver and suppressed variants share the base ID.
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
            { WA2000, "zoom_wa2000", "WA2000" },
            { 6, "zoom_rpg", "RPG" },
            { 7, "zoom_m203", "M203" },
        };

        constexpr auto End = WeaponSettings::FirstWeapon + std::size(Weapons); ///< One past the zoom rows.
        // Store the percentage added to 1x. Negative values select the two non-numeric choices.
        constexpr int Global = -2; ///< Inherit the shared setting.
        constexpr int Off = -1;    ///< Leave the original projection alone.

        /// Both zoom fields are bound before BLACK passes the hold-breath caption to Apt.
        /// @note 0x1312C6 and 0x1312E1 register hud_midzoom and hud_maxzoom in Variables[0].
        ///       At 0x1312FC the last call precedes the return from the scope initializer.
        constexpr foundry::game::CodeSite Scope[] = {
            { { 0x001312FC }, "E8 ? ? ? ? 5F 5E B0 01 5B 8B E5 5D C2 04 00" }
        };

        /// Changes the two short stage captions only while they have a known value.
        /// @param stages Use stage numbers for a remapped scope, otherwise restore the native captions.
        /// @note The two four-unit UTF-16 buffers at 0x12AE32 and 0x12AE42 cannot fit fractional zoom values.
        void LabelScope(bool stages) noexcept
        {
            using black::ExternVariable;
            using black::FrontEnd;
            const auto* front = FrontEnd::Get();
            if (!front)
                return;
            const auto& entries = front->Variables[static_cast<std::size_t>(FrontEnd::VariableTable::Other)].Entries;
            const auto label = [&](std::uint32_t hash, std::u16string_view original, std::u16string_view stage)
            {
                const auto found = std::ranges::find(entries, hash, &ExternVariable::Hash);
                if (found == entries.end() || !found->Bindings || found->Type != ExternVariable::Kind::WideText || !found->Value)
                    return;
                auto* const text = found->Value.As<char16_t>().Get();
                const auto from = stages ? original : stage;
                const auto to = stages ? stage : original;
                if (std::u16string_view(text, from.size()) != from || text[from.size()])
                    return;
                std::ranges::copy(to, text);
                text[to.size()] = u'\0';
            };
            label(0x00748F5C, u"x2", u"I");
            label(0xB6C8774D, u"x5", u"II");
        }

        /// @return Sound, camera and sight definitions in WeaponSettings::Row order.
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
                ModSetting::Toggle("pistol_sights", "gameplay-enhancements/iron_sights", true),
                ModSetting::Range("maximum_zoom", "gameplay-enhancements/maximum_zoom", Off, Off, 100),
            };
            rows.reserve(End);
            for (const auto& sight : Weapons)
                rows.push_back(ModSetting::Range(std::string(sight.Key), std::string(sight.Name), Global, Global, 100));
            return rows;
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

    WeaponSettings::WeaponSettings(foundry::ModContext& context, const foundry::game::CodeSearch& code) :
        Page(context, Definitions(), [this](std::size_t index)
    {
        if (index >= MaximumZoom)
            ApplyZoom();
    }, { .Describe = [this](std::size_t index)
    {
        return index >= MaximumZoom ? ZoomText(Page.Value(index)) : std::string();
    } })
    {
        using namespace foundry::ui::options;
        auto link = Page.MakeLink("gameplay-enhancements/aim_down_sights", Sights, End);
        link.GetLinked()->Actions[static_cast<std::size_t>(OptionCommand::Defaults)] = { "foundry-display/defaults", {}, [this]
        {
            Page.Restore(Sights, End);
            return true;
        } };
        const auto& display = pages::Interface;
        foundry::GetRuntime().GetOptions().Page(display.ID, std::string(display.Title), display.Order)->Add(std::move(link), 800);
        ApplyZoom();
        if (black::FrontEnd::Current && foundry::game::Present(code, "scope labels", Scope))
        {
            context.Hooks.HookInstruction(Scope[0].Address, [this](bjit::hook::InstructionContext&)
            {
                if (stages)
                    LabelScope(true);
            });
            scopeLabels = true;
        }
    }

    WeaponSettings::~WeaponSettings()
    {
        for (const auto& sight : Weapons)
            foundry::display::SetAimZoom(sight.ID, {});
    }

    void WeaponSettings::ApplyZoom() noexcept
    {
        const int shared = Page.Value(MaximumZoom);
        std::size_t row = FirstWeapon;
        for (const auto& sight : Weapons)
        {
            const int setting = Page.Value(row++);
            const int value = setting == Global ? shared : setting;
            const float maximum = value == Off ? 0.f : 1.f + static_cast<float>(value) * .01f;
            foundry::display::SetAimZoom(sight.ID, { maximum, sight.Travel });
            if (sight.ID == WA2000 && stages != (value != Off))
            {
                stages = value != Off;
                if (scopeLabels)
                    LabelScope(stages);
            }
        }
    }
}
