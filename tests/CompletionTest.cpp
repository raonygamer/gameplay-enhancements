#include <gameplay/Completion.hpp>
#include <gameplay/ProgressFile.hpp>
#include <runner/tests/Suite.hpp>

#include <cstdio>

namespace
{
    using black::Difficulty;
    using black::MissionResult;

    /// The game's weights at 0x28AF7C.
    constexpr gameplay::CompletionWeights Weights = { {
        { 1, 2, 2, 2, 3, 3, 3, 4 },
        { 2, 4, 4, 4, 4, 4, 4, 4 },
        { 3, 5, 5, 5, 5, 5, 6, 6 },
        { 1, 1, 1, 1, 1, 1, 2, 2 },
    } };
    /// The game's ranks per percent at 0x28B51C.
    constexpr float RankScale = 0.05f;

    /// @return A profile as the reset leaves it, every mission unplayed and locked.
    black::CampaignProgress Fresh()
    {
        black::CampaignProgress game = {};
        for (auto& difficulty : game.Missions)
        {
            difficulty = gameplay::UnplayedMissions();
        }
        return game;
    }

    /// @param game The profile to complete.
    /// @param result Each mission's result on every difficulty.
    void CompleteAll(black::CampaignProgress& game, MissionResult result)
    {
        for (auto& difficulty : game.Missions)
        {
            for (auto& mission : difficulty)
            {
                mission.Result = result;
                mission.Unlocked = 1;
            }
        }
    }

    int failures = 0;

    /// @param passed Whether the check held.
    /// @param what What was checked.
    void Check(bool passed, const char* what)
    {
        if (!passed)
        {
            std::fprintf(stderr, "FAIL: %s\n", what);
            ++failures;
        }
    }
}

static int Run()
{
    const gameplay::InsaneMissions none = gameplay::UnplayedMissions();
    {
        const auto game = Fresh();
        const auto score = gameplay::Score(game, none, Weights, RankScale);
        Check(score.Percent == 0 && score.Rank == 0 && score.Stars == 0, "fresh profile scores nothing");
        Check(!gameplay::IsInsaneOpen(game, 0), "INSANE closed before Hard");
    }
    {
        // The game's 100 percent: Black Ops rank, INSANE untouched, a tenth of the new total missing.
        auto game = Fresh();
        CompleteAll(game, MissionResult::TargetMet);
        const auto score = gameplay::Score(game, none, Weights, RankScale);
        Check(score.Rank == black::Completion::TopRank, "game complete reaches the top rank");
        Check(score.Percent == 90, "game complete is 100 of 110 shares");
        Check(score.Stars == 1, "INSANE unfinished gives one star");
    }
    {
        // Everything, INSANE included.
        auto game = Fresh();
        CompleteAll(game, MissionResult::TargetMet);
        auto insane = none;
        for (auto& mission : insane)
        {
            mission.Result = MissionResult::Completed;
        }
        const auto score = gameplay::Score(game, insane, Weights, RankScale);
        Check(score.Percent == 100 && score.Stars == 2, "everything complete gives 100 percent and two stars");
    }
    {
        // INSANE completed on a mission whose Hard did not meet its target does not count.
        auto game = Fresh();
        CompleteAll(game, MissionResult::Completed);
        auto insane = none;
        insane[0].Result = MissionResult::TargetMet;
        Check(!gameplay::IsInsaneOpen(game, 0), "Hard completed without its target keeps INSANE closed");
        const auto score = gameplay::Score(game, insane, Weights, RankScale);
        Check(score.Percent == 90 && score.Stars == 1, "closed INSANE missions add nothing");
        game.Missions[static_cast<std::size_t>(Difficulty::Hard)][0].Result = MissionResult::TargetMet;
        Check(gameplay::Score(game, insane, Weights, RankScale).Percent == 91, "an open INSANE mission adds its share");
    }
    {
        // Attempted and locked missions do not count, as the game's own rule.
        auto game = Fresh();
        game.Missions[0][0].Result = MissionResult::Completed;
        game.Missions[0][1].Result = MissionResult::Attempted;
        game.Missions[0][1].Unlocked = 1;
        Check(gameplay::Score(game, none, Weights, RankScale).Percent == 0, "locked or attempted missions add nothing");
        game.Missions[0][0].Unlocked = 1;
        const auto score = gameplay::Score(game, none, Weights, RankScale);
        Check(score.Percent == 0 && score.Rank == 0, "one share of 110 rounds down to zero");
    }
    {
        // A rank below the top earns no stars, whatever INSANE holds.
        auto game = Fresh();
        CompleteAll(game, MissionResult::TargetMet);
        game.Missions[0][7].Result = MissionResult::Unplayed;
        const auto score = gameplay::Score(game, none, Weights, RankScale);
        Check(score.Rank == 4 && score.Stars == 0, "96 percent of the game ranks below the top without stars");
    }
    return failures == 0 ? 0 : 1;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
