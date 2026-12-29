#pragma once

#include <foundry/GPointer.hpp>
#include <foundry/HookGroup.hpp>
#include <foundry/game/CodeSite.hpp>

namespace black
{
    struct StageData;
}

namespace gameplay
{
    class InsaneRun;
}

namespace gameplay::encounters
{
    /// The window sniper and museum attack in INSANE Veblensk.
    class Veblensk
    {
    public:
        /// @param code Running title's instruction search.
        /// @return Whether all staging and creation sites match this release.
        static bool Supported(const foundry::game::CodeSearch& code);

        /// @param hooks Hooks owned by the mod.
        /// @param insane Live difficulty decision, including a joined campaign.
        Veblensk(foundry::HookGroup& hooks, const InsaneRun& insane);

    private:
        struct Resources;

        /// @param stage Unit after relocation, before allocation of the native object tables.
        /// @return Whether the weapon assets and the complete wave were installed.
        bool Prepare(black::StageData& stage);

        /// @return Whether the added resources are available in title memory.
        bool Load();

        bool ready = false;                     ///< This stage owns both the extra templates and the matching assets.
        const InsaneRun& run;                   ///< Borrowed from the difficulty feature.
        foundry::GPointer<Resources> resources; ///< Retained once for the title, like BLACK's equipment dictionaries.
    };
}
