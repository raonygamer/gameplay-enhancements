#pragma once

#include <gameplay/network/SoldierLean.hpp>

#include <foundry/GAllocation.hpp>
#include <foundry/events/EventBus.hpp>

#include <vector>

namespace black
{
    struct Character;
}

namespace foundry
{
    struct ModContext;

    namespace game
    {
        struct CharacterDrawing;
    }
}

namespace gameplay
{
    class InsaneRun;

    namespace network
    {
        class CampaignRules;
    }
}

namespace gameplay::ai
{
    class SquadTactics;

    /// Presents the simulation's cover movement on native soldiers, including remote ones.
    /// All state is sampled and consumed on the title thread. Drawing never steers a brain.
    class SoldierAnimator
    {
    public:
        /// @param context Owner of the title hooks and guest pages.
        /// @param insane Lifetime of the current INSANE mission.
        /// @param simulation Source of actual sight and muzzle displacement.
        /// @param campaign Optional network authority and receivers.
        SoldierAnimator(foundry::ModContext& context, const InsaneRun& insane, const SquadTactics& simulation, network::CampaignRules& campaign);

        /// Sample living actors once per title frame and publish sparse pose changes.
        void Update();

    private:
        using Clock = network::RemotePoseTable::Clock; ///< Real time for packet spacing and expiry.

        /// Follows one local controller slot. Poses are invalidated when its spawn changes.
        struct Slot
        {
            std::uint64_t Key = 0;        ///< Script identity as seen on both machines.
            std::uint64_t Stamp = 0;      ///< Last title frame containing this actor.
            black::Vector3 Offset{};      ///< Horizontal eye travel in world space.
            unsigned Returns = 0;         ///< Remaining explicit centre samples on release.
            foundry::GAllocation Buffers; ///< Stable guest storage, retained across reuse of the slot.
            Clock::time_point Retry{};    ///< Throttle a failed page reservation.
        };

        /// @param body Owner of the submitted rig.
        /// @return Current validated pose, or null if inactive or unavailable.
        const Slot* Find(const black::Character& body) const noexcept;

        /// @param draw Final skin and equipment after any other animation work.
        void Draw(foundry::game::CharacterDrawing& draw) const noexcept;

        bjit::guest::Machine& machine;                   ///< Owns the borrowed palette storage.
        const InsaneRun& run;                            ///< Only INSANE modifies native poses.
        const SquadTactics& tactics;                     ///< Evaluated on the authority only.
        network::CampaignRules& rules;                   ///< Session that owns remote postures.
        std::vector<Slot> slots;                         ///< Grows with local controllers, never with packet IDs.
        std::uint64_t frame = 0;                         ///< Draw generation and palette rotation.
        std::uint64_t launch = 0;                        ///< Resets interpolation on mission restart.
        Clock::time_point next{};                        ///< Next eligible sample for the network.
        foundry::events::EventBus::Subscription drawing; ///< Unsubscribed before slot destruction.
    };
}
