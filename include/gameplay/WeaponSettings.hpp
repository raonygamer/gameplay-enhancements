#pragma once

#include <foundry/Mod.hpp>
#include <foundry/ui/options/ModSettingsPage.hpp>

namespace gameplay
{
    /// Shared settings file for weapon controls on the sound and camera pages.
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
            Sights        ///< Align supported pistol sights while aiming.
        };

        /// @param context Settings directory and section for this mod.
        explicit WeaponSettings(foundry::ModContext& context);

        foundry::ui::options::ModSettingsPage Page; ///< Owns row values and persistence.
    };
}
