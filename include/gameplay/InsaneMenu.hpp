#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/InsaneProgress.hpp>
#include <gameplay/InsaneRun.hpp>

#include <foundry/events/EventBus.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace gameplay
{
    /// INSANE on the front end's native pages: its row on the difficulty page, its name on the mission's
    /// information, results and briefing, and the operator profile's completion with it counted.
    ///
    /// @note Handlers run on the title's thread as the pages publish their events. Its texts are the mod's
    ///       translations, which the mod attaches.
    class GAMEPLAY_API InsaneMenu
    {
    public:
        static constexpr std::string_view ChoiceID = "gameplay-enhancements/insane";   ///< The difficulty row's ID.
        static constexpr std::string_view CaptionKey = "gameplay-enhancements/insane"; ///< INSANE's name.
        /// The difficulty page's text for INSANE.
        static constexpr std::string_view DescriptionKey = "gameplay-enhancements/insane_description";

        /// Subscribes to the pages' events.
        ///
        /// @param insane The INSANE progress shown, which outlives this.
        /// @param run The INSANE run started and named, which outlives this.
        InsaneMenu(InsaneProgress& insane, InsaneRun& run);

    private:
        /// @return The position in Mission::Levels of the level the front end selected, if any.
        static std::optional<std::size_t> GetSelectedMission() noexcept;

        /// Formats a percent with the game's FE_TOTALCOMPLETIONFORMAT, as the operator profile does.
        ///
        /// @param percent Whole percent.
        /// @return The text, as "90%".
        static std::string FormatPercent(std::int32_t percent);

        InsaneProgress& progress;                                      ///< INSANE missions shown.
        InsaneRun& run;                                                ///< INSANE run started from the row.
        std::array<foundry::events::EventBus::Subscription, 5> events; ///< The pages' events.
    };
}
