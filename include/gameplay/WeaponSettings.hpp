#pragma once

#include <gameplay/Export.hpp>

#include <foundry/Mod.hpp>
#include <foundry/ui/options/ModSettingsPage.hpp>

namespace gameplay
{
    /// Shared settings file for weapon controls across the options pages.
    struct GAMEPLAY_API WeaponSettings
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
            Silver,       ///< Use the silver models and textures on the next mission load.
            Golden,       ///< Select the golden finish where the active profile has earned it.
            M16A2,        ///< Accept the bonus starting weapon on eligible missions.
            AmmoEasy,     ///< Unlimited reserves on Easy.
            AmmoNormal,   ///< Unlimited reserves on Normal.
            AmmoHard,     ///< Unlimited reserves on Hard.
            AmmoBlackOps, ///< Unlimited reserves on Black Ops.
            AmmoInsane,   ///< Unlimited reserves on INSANE.
            Sights,       ///< Align supported iron sights while aiming.
            MaximumZoom,  ///< Magnification for all weapons without a custom value.
            FirstWeapon   ///< Start of the individual zoom settings.
        };

        /// @param context Settings directory and section for this mod.
        explicit WeaponSettings(foundry::ModContext& context);

        /// Releases the camera overrides before removing the menu rows.
        ~WeaponSettings();

        foundry::ui::options::ModSettingsPage Page; ///< Owns row values and persistence.

    private:
        /// Publishes the weapon choices on load and after menu changes.
        void ApplyZoom() const noexcept;
    };
}
