#pragma once

#include <multiplayer/API.hpp>

#include <optional>

/// Gameplay+ session policies.
namespace gameplay::network
{
    /// Host ammunition policy scoped to matching campaign loads.
    class CampaignRules
    {
    public:
        /// @param service bMultiplayer service borrowed through shutdown.
        explicit CampaignRules(multiplayer::API& service) noexcept;

        /// @return Whether campaign rules need sampling this frame.
        bool IsActive() const noexcept;

        /// @param insane Whether the custom difficulty is active locally.
        /// @param unlimited Local reserve rule before any override.
        /// @return Host override for a matching guest or no value for local play.
        std::optional<bool> Update(bool insane, bool unlimited) noexcept;

        /// @param data Versioned host policy.
        /// @param host Latest host sample.
        /// @param local Latest local sample.
        /// @param insane Local custom difficulty.
        /// @return The host's reserve rule only for the same campaign stage and difficulty.
        static std::optional<bool> Match(multiplayer::Bytes data, const multiplayer::Player& host, const multiplayer::Player& local, bool insane) noexcept;

    private:
        static constexpr std::uint32_t Channel = 0x2B504D47; ///< Gameplay+ rule channel.
        multiplayer::API& network;                           ///< Owned by the required dependency.
        bool published = false;                              ///< Withdraw only after publishing in a mission.
    };
}
