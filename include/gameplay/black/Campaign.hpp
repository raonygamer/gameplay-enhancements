#pragma once

#include <foundry/GPointer.hpp>
#include <foundry/Padding.hpp>
#include <foundry/black/Black.hpp>
#include <foundry/game/CodeSearch.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

/// @file
/// BLACK's campaign progress, as the live profile keeps it (USA default.xbe).

namespace black
{
    using foundry::GPointer;
    using foundry::Padding;

    /// The campaign's difficulties, by the index the game keeps in Game::Difficulty.
    ///
    /// @note The difficulty names come from these indices at 0x1F7FC0: FE_EASY, FE_NORMAL, FE_HARD and
    ///       FE_BLACKOPS.
    enum class Difficulty : std::uint32_t
    {
        Easy,
        Normal,
        Hard,
        BlackOps,
    };

    /// Number of difficulties the profile keeps progress for.
    inline constexpr std::size_t DifficultyCount = 4;

    /// How far a mission's play on one difficulty got.
    ///
    /// @note The live profile's reset writes Unplayed (0x1F5530); the mission's record keeps the best result at
    ///       0x1FCA28. LevelSelect marks a difficulty done only for TargetMet (0x11B8B7), and the operator profile
    ///       counts any result past Attempted (0x11C4DA).
    enum class MissionResult : std::int32_t
    {
        Unplayed = -1,
        Attempted = 0,
        Completed = 1,
        TargetMet = 2, ///< Completed with the difficulty's objective target met.
    };

    /// One mission's progress on one difficulty.
    ///
    /// @note The mission's record writes the rest of the entry through EBP from 0x1FC6B7 to 0x1FC7FB: body count,
    ///       best time, objectives and flags.
    struct MissionProgress
    {
        MissionResult Result;         ///< Best result reached.
        Padding<0x1A - 0x4> Unknown4; ///< Unmapped statistics.
        /// Whether the mission can be started on this difficulty, which StartLevel requires (0x124D2E).
        std::uint8_t Unlocked;
        Padding<0x20 - 0x1B> Unknown1B; ///< Unmapped bytes after Unlocked.
    };

    static_assert(sizeof(MissionProgress) == 0x20 && offsetof(MissionProgress, Result) == 0 && offsetof(MissionProgress, Unlocked) == 0x1A);

    /// The live profile's head: its progress through the campaign.
    ///
    /// @note SetupOperatorProfileStrings walks Missions from 0x2D0D84 to 0x2D1184 (0x11C4C5), StartLevel indexes it
    ///       by difficulty times eight plus the mission's position in Mission::Levels (0x124D28).
    struct CampaignProgress
    {
        /// Per difficulty, the last mission the record unlocked on it (0x1FC903).
        std::array<std::uint8_t, DifficultyCount> LastUnlocked;
        /// Each difficulty's missions, in the order of Mission::Levels.
        std::array<std::array<MissionProgress, Mission::Count>, DifficultyCount> Missions;

        /// The live profile, which the profile's image applies to (0x1FB3A9) and the mission's record updates.
        static GPointer<CampaignProgress>::Resolved Live;

        /// Reads the resolved live profile.
        ///
        /// @return The profile, or null if its address did not resolve.
        static CampaignProgress* Get() noexcept
        {
            return Live.Get();
        }
    };

    static_assert(offsetof(CampaignProgress, Missions) == 4 && sizeof(CampaignProgress) == 0x404);

    /// The operator profile's completion: each mission's share of it and the rank it gives.
    ///
    /// @note SetupOperatorProfileStrings (0x11C480) adds Weights of each counted mission, then multiplies the sum
    ///       by RankScale and truncates it into the rank, from 0 to 5 (0x11C56C).
    struct Completion
    {
        /// Highest rank, which reads "Black Ops" (FE_LEVELRATING_5).
        static constexpr std::int32_t TopRank = 5;
        /// Percent each mission adds, by difficulty and mission: 20, 30, 40 and 10 per difficulty, 100 in all.
        static GPointer<const std::array<std::array<std::int8_t, Mission::Count>, DifficultyCount>>::Resolved Weights;
        /// What a percent is worth in ranks: 0.05.
        static GPointer<const float>::Resolved RankScale;
    };

    /// Maps this file's symbols to the running release.
    ///
    /// @param code Search over the loaded title image.
    /// @return Whether every symbol resolved.
    bool ResolveCampaign(const foundry::game::CodeSearch& code);
}
