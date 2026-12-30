#pragma once

#include <foundry/GPointer.hpp>
#include <foundry/HookGroup.hpp>
#include <foundry/events/EventBus.hpp>
#include <foundry/game/CodeSite.hpp>
#include <foundry/script/UnitEvents.hpp>

#include <atomic>

/// Gameplay+ difficulty selection.
namespace gameplay
{
    class InsaneRun;
}

/// INSANE changes to the opening mission.
namespace gameplay::encounters
{
    /// The window sniper and museum attack in INSANE Veblensk.
    class Veblensk
    {
    public:
        /// @param code Running title's instruction search.
        /// @return Whether the required symbols and the rifle drop site match this release.
        /// @note USA 0x1E7213 drops a soldier’s gun using a pose and a linear velocity on the stack.
        static bool Supported(const foundry::game::CodeSearch& code);

        /// @param hooks Hooks owned by the mod.
        /// @param insane Live difficulty decision, including a joined campaign.
        Veblensk(foundry::HookGroup& hooks, const InsaneRun& insane);

    private:
        /// Title-owned model block shared across visits.
        struct Resources;

        /// @param event Unit after relocation, before allocation of the native object tables.
        /// @return Whether the weapon assets and the complete wave were installed.
        bool Prepare(foundry::script::Preparing& event);

        /// @return Whether the added resources are available in title memory.
        bool Load();

        std::atomic<std::uint64_t> ready = 0;              ///< Successful load, retained across checkpoint reactivation.
        const InsaneRun& run;                              ///< Borrowed from the difficulty feature.
        foundry::GPointer<Resources> resources;            ///< Retained once for the title, like BLACK's equipment dictionaries.
        foundry::events::EventBus::Subscription preparing; ///< Adds the breach and its models to the incoming stage.
        foundry::events::EventBus::Subscription changed;   ///< Retires ownership only on final release.
    };
}
