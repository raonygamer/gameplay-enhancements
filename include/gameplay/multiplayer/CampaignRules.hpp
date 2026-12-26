#pragma once

#include <gameplay/Export.hpp>

#include <multiplayer/API.hpp>

#include <optional>

/// Gameplay+ session policies.
namespace gameplay::network
{
    /// Rules fixed when BLACK creates the mission's weapon definitions.
    struct Loadout
    {
        bool Insane = false; ///< Black Ops is serving an INSANE run.
        bool Gold = false;   ///< Player gold outside INSANE.
        bool Silver = false; ///< The retail silver weapon set.
    };

    /// Host campaign choices scoped to a session and destination.
    class GAMEPLAY_API CampaignRules
    {
    public:
        /// @param service bMultiplayer service borrowed through shutdown.
        explicit CampaignRules(multiplayer::API& service) noexcept;

        /// @return Whether campaign rules need sampling this frame.
        bool IsActive() const noexcept;

        /// @param host Host sample for the pending mission.
        /// @param final Whether to fall back to the retail weapon set if Gameplay+ is absent.
        /// @return Whether the guest can start loading this mission now.
        bool Prepare(const multiplayer::Player& host, bool final) noexcept;

        /// @param level Disc level being loaded.
        /// @param difficulty Retail difficulty index.
        /// @return Host loadout for this mission or no override outside its guest session.
        std::optional<Loadout> GetLoadout(std::uint8_t level, std::uint32_t difficulty) const noexcept;

        /// @param insane Whether the custom difficulty is active locally.
        /// @param unlimited Local reserve rule before any override.
        /// @param gold Whether gold is selected outside INSANE.
        /// @return Host override for a matching guest or no value for local play.
        std::optional<bool> Update(bool insane, bool unlimited, bool gold) noexcept;

        /// @param data Versioned host policy.
        /// @param host Latest host sample.
        /// @return Settings for the advertised mission only.
        static std::optional<Loadout> Decode(multiplayer::Bytes data, const multiplayer::Player& host) noexcept;

        /// @param data Versioned host policy.
        /// @param host Latest host sample.
        /// @param local Latest local sample.
        /// @param insane Local custom difficulty.
        /// @return The host's reserve rule for the matching mission.
        static std::optional<bool> Match(multiplayer::Bytes data, const multiplayer::Player& host, const multiplayer::Player& local, bool insane) noexcept;

    private:
        /// The most recent validated reserve rule. A different host or mission cannot inherit it.
        struct Reserves
        {
            std::uint32_t Owner;     ///< Occupant of the host slot.
            std::uint8_t Remote;     ///< Host load number.
            std::uint8_t Local;      ///< Guest load number.
            std::uint8_t Level;      ///< Mission both confirmed.
            std::uint8_t Difficulty; ///< Retail difficulty.
            bool Insane;             ///< Gameplay+ difficulty.
            bool Unlimited;          ///< Whether to replenish reserves.
        };

        std::optional<Reserves> reserves;                    ///< Retained while this session recovers a missing sample.
        static constexpr std::uint32_t Channel = 0x2B504D47; ///< Gameplay+ rule channel.
        multiplayer::API& network;                           ///< Owned by the required dependency.
        bool published = false;                              ///< Withdraw only after publishing in a mission.
        std::uint32_t owner = 0;                             ///< Host incarnation for the prepared loadout.
        std::uint8_t level = 0;                              ///< Prepared level, retained across a retry.
        std::uint8_t difficulty = 0;                         ///< Prepared retail difficulty.
        bool retail = false;                                 ///< No Gameplay+ policy arrived before BLACK began loading.
        Loadout prepared;                                    ///< Fixed decisions before title resource loading.
    };
}
