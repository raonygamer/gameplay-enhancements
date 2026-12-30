#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/InsaneProgress.hpp>

#include <foundry/HookGroup.hpp>
#include <foundry/events/EventBus.hpp>
#include <foundry/game/CodeSite.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <optional>

namespace gameplay
{
    /// A mission played on INSANE: Black Ops' mission, which the game starts, plays, records and reports as Black
    /// Ops, recorded in INSANE's progress instead of Black Ops'.
    ///
    /// The INSANE choice asks the game to start the mission on Black Ops. StartLevel then plays it if Hard met the
    /// mission's objective target, whatever Black Ops' own unlock says. While the run lasts, the mission's record and
    /// the results' setup read and write the INSANE entry where they would Black Ops', and the record leaves out the
    /// unlocks and rewards. The run lasts until the front end shows the mission map, the difficulty page or a title
    /// menu.
    ///
    /// @note Runs on the title's thread.
    class GAMEPLAY_API InsaneRun
    {
    public:
        /// The instructions it hooks, and those it goes on at, in the order Sites lists them.
        static const std::array<foundry::game::CodeSite, 7> Sites;

        /// Follows the game's start, record and results through its hooks.
        ///
        /// @param hooks The mod's hooks, which outlive this.
        /// @param insane The INSANE progress written in Black Ops' place, which outlives this.
        InsaneRun(foundry::HookGroup& hooks, InsaneProgress& insane);

        /// Keeps one owner of the run.
        InsaneRun(const InsaneRun&) = delete;
        /// Keeps one owner of the run.
        InsaneRun& operator=(const InsaneRun&) = delete;

        /// Asks the game to start a mission on INSANE, as the difficulty page's INSANE choice does.
        ///
        /// @param mission Position in Mission::Levels of the mission selected.
        /// @return Whether the game took the request.
        bool Choose(std::size_t mission);

        /// Matches a host launch that bypasses the retail difficulty selector.
        /// @param level Disc level number.
        /// @param insane Whether this Black Ops mission is the host's INSANE run.
        void Join(std::uint8_t level, bool insane);

        /// @return Whether an INSANE run is being played, recorded or reported.
        /// @note Safe on any of the title's threads.
        bool IsActive() const noexcept;

        /// @return Serial of the latest INSANE launch on the title thread, preserved across unit handovers.
        std::uint64_t GetLaunch() const noexcept
        {
            return launch;
        }

        /// @return Progress for the active slot, independent of the current mission difficulty.
        InsaneMissions ReadMissions() const
        {
            return progress.ReadLive();
        }

        /// @return Whether the last mission started was started on INSANE.
        bool WasLastInsane() const noexcept
        {
            return lastInsane;
        }

    private:
        /// Starts a run of the mission, or ends the run without one.
        ///
        /// @param mission Position in Mission::Levels of the mission the run plays, or none.
        void SetActive(std::optional<std::size_t> mission) noexcept;

        /// @param entry A title address.
        /// @return Whether it is the live profile's Black Ops entry for the run's mission.
        bool IsRunEntry(bjit::guest::Address entry) const noexcept;

        /// @return The run's INSANE entry in title memory, or zero without a run or live missions.
        bjit::guest::Address GetInsaneEntry();

        InsaneProgress& progress;                            ///< Where the run's results go.
        std::optional<std::size_t> chosen;                   ///< Mission the INSANE choice asked to start, until StartLevel.
        std::optional<std::size_t> active;                   ///< Mission the run plays.
        std::uint64_t launch = 0;                            ///< Distinguishes consecutive plays of the same mission.
        std::atomic<bool> playing = false;                   ///< Whether active holds a mission, for the other threads.
        foundry::GPointer<black::MissionProgress> temporary; ///< One reusable result for a locked guest mission.
        bool practice = false;                               ///< Keep an ineligible run out of both campaign records.
        bool lastInsane = false;                             ///< Whether StartLevel last started an INSANE run.
        foundry::events::EventBus::Subscription opened;      ///< Ends the run as the front end leaves the mission.
    };
}
