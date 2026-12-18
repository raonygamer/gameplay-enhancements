#include <gameplay/black/Campaign.hpp>

#include <array>

/// @file
/// Each symbol's place in the USA release and the code that shows what it is.

namespace black
{
    /// @note StartLevel compares its entries' Unlocked through 0x2D0D9E (0x124D2E); the image applies to it with
    ///       EDX = 0x2D0D80 (0x1FB3A9).
    constinit decltype(CampaignProgress::Live) CampaignProgress::Live = { "CampaignProgress::live", 0x002D0D80 };
    /// @note movsx through 0x28AF7C to 0x28AF7F by difficulty and mission (0x11C4E3).
    constinit decltype(Completion::Weights) Completion::Weights = { "Completion::weights", 0x0028AF7C };
    /// @note mulss with the completion's sum (0x11C570).
    constinit decltype(Completion::RankScale) Completion::RankScale = { "Completion::rankScale", 0x0028B51C };

    bool ResolveCampaign(const foundry::game::CodeSearch& code)
    {
        bool resolved = true;
        for (foundry::detail::ResolvedAddress* symbol : std::array<foundry::detail::ResolvedAddress*, 3>{ &CampaignProgress::Live, &Completion::Weights, &Completion::RankScale })
        {
            resolved = symbol->Resolve(code) && resolved;
        }
        return resolved;
    }
}
