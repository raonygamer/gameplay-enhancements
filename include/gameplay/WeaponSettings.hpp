#pragma once

#include <foundry/Mod.hpp>
#include <foundry/game/CodeSearch.hpp>
#include <foundry/ui/options/ModSettingsPage.hpp>

namespace gameplay
{
    /// Shared settings file for weapon controls on the sound, camera and interface pages.
    struct WeaponSettings
    {
        /// Row indices in Page.
        enum Row : std::size_t
        {
            Enabled,      ///< Supersonic bullet crack.
            Volume,       ///< Crack gain.
            OwnWhiz,      ///< The player's own bullet-by sound.
            Reports,      ///< Generated weapon reports.
            ReportVolume, ///< Report gain.
            Motion,       ///< Visual recoil scale.
            Sights,       ///< Align supported iron sights while aiming.
            MaximumZoom,  ///< Magnification for all weapons without a custom value.
            FirstWeapon   ///< Start of the individual zoom settings.
        };

        /// @param context Settings directory and section for this mod.
        /// @param code Loaded title used to verify the sniper scope text bindings.
        WeaponSettings(foundry::ModContext& context, const foundry::game::CodeSearch& code);

        /// Releases the camera overrides before removing the menu rows.
        ~WeaponSettings();

        foundry::ui::options::ModSettingsPage Page; ///< Owns row values and persistence.

    private:
        /// Publishes the weapon choices on load and after menu changes.
        void ApplyZoom() noexcept;

        bool scopeLabels = false; ///< The scope registration hook matches this title.
        bool stages = false;      ///< The WA2000 has a custom maximum.
    };
}
