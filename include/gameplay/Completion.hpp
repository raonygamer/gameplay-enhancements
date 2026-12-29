#pragma once

#include <gameplay/Export.hpp>

#include <foundry/black/Profile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace gameplay
{
    /// One profile's INSANE missions, in the order of Mission::Levels and the game's own layout.
    using InsaneMissions = std::array<black::MissionProgress, black::Mission::Count>;

    /// Each mission's share of the completion, by difficulty and mission, as Completion::Weights holds it.
    using CompletionWeights = std::array<std::array<std::int8_t, black::Mission::Count>, black::DifficultyCount>;

    /// The operator profile's completion with INSANE counted.
    struct CompletionScore
    {
        std::int32_t Percent = 0; ///< Whole percent of the game's missions and INSANE's together, rounded down.
        std::int32_t Rank = 0;    ///< The game's own rank, from its own missions alone, 0 to Completion::TopRank.
        /// Stars after the top rank: one while an INSANE mission is left, two once nothing is.
        std::uint32_t Stars = 0;
    };

    /// Tests whether a game mission counts toward the completion, as the operator profile counts it.
    ///
    /// @note SetupOperatorProfileStrings skips a mission that is locked, unplayed or only attempted (0x11C4D2).
    /// @param progress The mission's progress on one difficulty.
    /// @return Whether it is unlocked and completed.
    GAMEPLAY_API bool Counts(const black::MissionProgress& progress) noexcept;

    /// Tests whether INSANE is open on a mission: its Hard play met the objective target, which the difficulty page
    /// marks as Hard's completion.
    ///
    /// @param game The live profile.
    /// @param mission Position in Mission::Levels.
    /// @return Whether the mission's Hard result is TargetMet.
    GAMEPLAY_API bool IsInsaneOpen(const black::CampaignProgress& game, std::size_t mission) noexcept;

    /// Tests whether an INSANE mission counts toward the completion: open and completed.
    ///
    /// @param game The live profile.
    /// @param insane The profile's INSANE missions.
    /// @param mission Position in Mission::Levels.
    /// @return Whether the mission adds its share.
    GAMEPLAY_API bool CountsInsane(const black::CampaignProgress& game, const InsaneMissions& insane, std::size_t mission) noexcept;

    /// Recalculates the completion with INSANE's missions weighted as Black Ops', and the game's own rank.
    ///
    /// @param game The live profile.
    /// @param insane The profile's INSANE missions.
    /// @param weights The game's completion weights.
    /// @param rankScale The game's ranks per percent.
    /// @return The percent of all shares, the game's rank and the stars it earns.
    GAMEPLAY_API CompletionScore Score(const black::CampaignProgress& game, const InsaneMissions& insane, const CompletionWeights& weights, float rankScale) noexcept;
}
