#include <gameplay/InsaneMenu.hpp>

#include <gameplay/Completion.hpp>
#include <gameplay/RankStar.hpp>

#include <foundry/I18n.hpp>
#include <foundry/Logger.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/i18n/Message.hpp>
#include <foundry/ui/screens/BriefingScene.hpp>
#include <foundry/ui/screens/DifficultyScene.hpp>
#include <foundry/ui/screens/MissionReportScene.hpp>
#include <foundry/ui/screens/MovieStage.hpp>
#include <foundry/ui/screens/OperatorProfileScene.hpp>

#include <string>

namespace gameplay
{
    namespace
    {
        namespace screens = foundry::ui::screens;
        using screens::MenuLabel;

        /// The game's Black Ops row, which INSANE's follows and takes the focus from.
        constexpr std::string_view BlackOpsID = "black-ops";

        /// @param key A key of Gameplay+'s translations.
        /// @return Its text in the active language.
        std::string Translate(std::string_view key)
        {
            const foundry::I18n& texts = foundry::GetRuntime().GetTexts();
            return texts.Text({}, key);
        }
    }

    InsaneMenu::InsaneMenu(foundry::ModContext& context, InsaneProgress& insane, InsaneRun& started) :
        progress(insane),
        run(started),
        texts(foundry::GetRuntime().GetTexts().Attach(context.ID, context.Directory))
    {
        if (!texts || !texts->Asset("assets/translations/menu.json"))
        {
            foundry::Logger::Warn("insane: translations unavailable");
        }
        auto& bus = foundry::GetRuntime().GetEvents();
        events[0] = bus.Subscribe<screens::DifficultyMenuBuilding>([this](screens::DifficultyMenuBuilding& menu)
        {
            const auto mission = GetSelectedMission();
            const black::CampaignProgress* const live = black::CampaignProgress::Get();
            if (!mission || !live)
            {
                return;
            }
            const bool open = IsInsaneOpen(*live, *mission);
            const bool done = progress.ReadLive()[*mission].Result == black::MissionResult::TargetMet;
            screens::MenuButton button = { std::string(ChoiceID), MenuLabel::Text(std::string(CaptionKey)), [this, chosen = *mission](black::FrontEnd&)
            {
                return run.Choose(chosen);
            } };
            menu.Choices.push_back({ std::move(button), std::nullopt, open, done, true });
            if (open && run.WasLastInsane() && menu.Focus == BlackOpsID)
            {
                menu.Focus = ChoiceID;
            }
        });
        events[1] = bus.Subscribe<screens::DifficultyPreview>([this](screens::DifficultyPreview& preview)
        {
            if (preview.Choice.Button.ID == ChoiceID)
            {
                // As the game's descriptions, which the page reads in capitals.
                preview.Description = foundry::i18n::Message::Upper(Translate(DescriptionKey));
            }
        });
        events[2] = bus.Subscribe<screens::MissionReportBuilding>([this](screens::MissionReportBuilding& report)
        {
            if (!run.IsActive())
            {
                return;
            }
            for (auto& line : report.Lines)
            {
                if (line.ID == "difficulty")
                {
                    line.Label = MenuLabel::Text(std::string(CaptionKey));
                }
            }
        });
        events[3] = bus.Subscribe<screens::BriefingBuilding>([this](screens::BriefingBuilding& briefing)
        {
            if (run.IsActive())
            {
                briefing.Difficulty = Translate(CaptionKey);
            }
        });
        events[4] = bus.Subscribe<screens::OperatorProfileBuilding>([this](screens::OperatorProfileBuilding& profile)
        {
            const black::CampaignProgress* const live = black::CampaignProgress::Get();
            const CompletionWeights* const weights = black::Completion::Weights.Get();
            const float* const scale = black::Completion::RankScale.Get();
            if (!live || !weights || !scale)
            {
                return;
            }
            const CompletionScore score = Score(*live, progress.ReadLive(), *weights, *scale);
            for (auto& stat : profile.Stats)
            {
                if (stat.ID == "completion")
                {
                    stat.Value = MenuLabel::Literal(FormatPercent(score.Percent));
                }
                else if (stat.ID == "rank" && score.Stars)
                {
                    stat.Suffix = std::make_shared<RankStarBlueprint>(score.Stars);
                    stat.SuffixWidth = RankStars::Width(score.Stars);
                }
            }
        });
    }

    std::optional<std::size_t> InsaneMenu::GetSelectedMission() noexcept
    {
        const black::Game* const game = black::Game::Get();
        const std::uint8_t* const levels = black::Mission::Levels.Get();
        if (!game || !levels)
        {
            return std::nullopt;
        }
        for (std::size_t mission = 0; mission < black::Mission::Count; ++mission)
        {
            if (levels[mission] == game->Level)
            {
                return mission;
            }
        }
        return std::nullopt;
    }

    std::string InsaneMenu::FormatPercent(std::int32_t percent)
    {
        const auto format = screens::GameStringText::Lookup(screens::GameStringText::GetID("FE_TOTALCOMPLETIONFORMAT"));
        const std::string_view pattern = format ? std::string_view(format.Get()) : std::string_view("%d%%");
        // The printf conversions the game's format takes: %d and %%.
        std::string text;
        for (std::size_t index = 0; index < pattern.size(); ++index)
        {
            if (pattern[index] == '%' && index + 1 < pattern.size() && (pattern[index + 1] == 'd' || pattern[index + 1] == '%'))
            {
                text += pattern[++index] == 'd' ? std::to_string(percent) : std::string("%");
            }
            else
            {
                text += pattern[index];
            }
        }
        return text;
    }
}
