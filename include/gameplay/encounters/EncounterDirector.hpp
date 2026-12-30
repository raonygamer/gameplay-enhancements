#pragma once

#include <gameplay/encounters/EncounterPlan.hpp>

#include <foundry/GAllocation.hpp>
#include <foundry/events/EventBus.hpp>
#include <foundry/script/UnitEvents.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <string_view>

/// Native title objects used while validating an arrival.
namespace black
{
    struct World;
}

/// Runtime services for loaded mods.
namespace foundry
{
    struct ModContext;
}

/// Gameplay+ campaign state.
namespace gameplay
{
    class InsaneRun;

    /// Rules shared with an admitted campaign.
    namespace network
    {
        class CampaignRules;
    }
}

/// INSANE additions and lifetime tracking.
namespace gameplay::encounters
{
    /// Adds optional posts to INSANE scripts on every peer. Only the simulation authority admits an arrival.
    class EncounterDirector
    {
    public:
        /// Registers the campaign script contributions and guards their arrivals.
        ///
        /// @param context Hook group and machine for the mod's lifetime.
        /// @param insane Local or joined difficulty decision, valid on the loading thread.
        /// @param campaign Session authority read on the title thread.
        /// @note USA 0x1B276F supplies level defaults to Enlist for normal infantry. The record's
        ///       weapon alone cannot select their gun. At 0x1B30D2 success spends one arrival.
        EncounterDirector(foundry::ModContext& context, const InsaneRun& insane, const network::CampaignRules& campaign);

    private:
        /// @param event The incoming script before allocation of native lists.
        /// @note No borrowed record or slot pointer survives the callback. The editor owns each addition.
        void Prepare(foundry::script::Preparing& event);

        /// @param record Template being enlisted on this machine.
        /// @return Successfully installed post or null, including after a conflicting edit was rejected.
        const Post* Identify(const black::SpawnRecord& record) const noexcept;

        /// @param world Current level.
        /// @param post Optional arrival whose activation has just become due.
        /// @return Empty if the post can be occupied, otherwise the reason to consume the arrival without spawning.
        /// @note Reserve space in both independent pools. USA 0x1AF893 removes the free brain
        ///       and 0x1899F0 independently searches for a behaviour. Both also serve the story actors.
        std::string_view Check(const black::World& world, const Post& post) const;

        /// @param eye World-space eye of a player on this approach.
        /// @param post Intended arrival.
        /// @return True only while the observer is still on the approach and geometry hides the arrival.
        /// @note Called only for a due optional arrival on the authority. Use solid sectors, never a nearby
        ///       actor or a movable prop, as the occluder.
        bool IsScreened(const std::array<float, 3>& eye, const Post& post) const;

        /// A cached file can be activated several times before the title evicts it.
        /// Keep the selected rule even when a conflict causes an optional edit to be rejected.
        struct Registration
        {
            std::atomic<std::uint64_t> Insane = 0;    ///< Relocation prepared during an INSANE run.
            std::atomic<std::uint64_t> Installed = 0; ///< Relocation whose posts were accepted by the editor.
        };

        std::array<std::array<Registration, EncounterPlan::UnitCount>, EncounterPlan::LevelCount> loads = {}; ///< Per-level, one-based unit registrations.
        const InsaneRun& run;                                                                                 ///< Borrowed difficulty feature.
        const network::CampaignRules& rules;                                                                  ///< Borrowed campaign provider state.
        bool trace;                                                                                           ///< Emit individual arrivals when the debug service is active.
        foundry::GAllocation scratch;                                                                         ///< Reusable aligned ray arguments on the simulation thread.
        foundry::events::EventBus::Subscription preparing;                                                    ///< Registers the unit's contribution.
        foundry::events::EventBus::Subscription reusing;                                                      ///< Requests a new file on entering or leaving INSANE.
        foundry::events::EventBus::Subscription changed;                                                      ///< Retires the matching relocation.
    };
}
