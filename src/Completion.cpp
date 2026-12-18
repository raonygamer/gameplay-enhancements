#include <gameplay/Completion.hpp>

#include <algorithm>

namespace gameplay
{
    namespace
    {
        using black::Difficulty;
        using black::MissionResult;

        /// @param result A mission's best result.
        /// @return Whether it completed the mission.
        bool IsCompleted(MissionResult result) noexcept
        {
            return result != MissionResult::Unplayed && result != MissionResult::Attempted;
        }
    }

    bool Counts(const black::MissionProgress& progress) noexcept
    {
        return progress.Unlocked != 0 && IsCompleted(progress.Result);
    }

    bool IsInsaneOpen(const black::CampaignProgress& game, std::size_t mission) noexcept
    {
        return mission < black::Mission::Count && game.Missions[static_cast<std::size_t>(Difficulty::Hard)][mission].Result == MissionResult::TargetMet;
    }

    bool CountsInsane(const black::CampaignProgress& game, const InsaneMissions& insane, std::size_t mission) noexcept
    {
        return IsInsaneOpen(game, mission) && IsCompleted(insane[mission].Result);
    }

    CompletionScore Score(const black::CampaignProgress& game, const InsaneMissions& insane, const CompletionWeights& weights, float rankScale) noexcept
    {
        // INSANE plays Black Ops' missions, and each takes Black Ops' share.
        const auto& insaneWeights = weights[static_cast<std::size_t>(Difficulty::BlackOps)];
        std::int32_t earned = 0;
        std::int32_t total = 0;
        for (std::size_t difficulty = 0; difficulty < black::DifficultyCount; ++difficulty)
        {
            for (std::size_t mission = 0; mission < black::Mission::Count; ++mission)
            {
                total += weights[difficulty][mission];
                earned += Counts(game.Missions[difficulty][mission]) ? weights[difficulty][mission] : 0;
            }
        }
        std::int32_t insaneEarned = 0;
        std::int32_t insaneTotal = 0;
        for (std::size_t mission = 0; mission < black::Mission::Count; ++mission)
        {
            insaneTotal += insaneWeights[mission];
            insaneEarned += CountsInsane(game, insane, mission) ? insaneWeights[mission] : 0;
        }

        CompletionScore score;
        const std::int32_t all = total + insaneTotal;
        score.Percent = all > 0 ? (earned + insaneEarned) * 100 / all : 0;
        // As the game truncates its float product into the rank (0x11C578).
        score.Rank = std::clamp(static_cast<std::int32_t>(static_cast<float>(earned) * rankScale), 0, black::Completion::TopRank);
        if (score.Rank == black::Completion::TopRank)
        {
            score.Stars = insaneEarned == insaneTotal ? 2 : 1;
        }
        return score;
    }
}
