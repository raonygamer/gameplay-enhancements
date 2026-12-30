#pragma once

#include <gameplay/Export.hpp>
#include <gameplay/network/Loadout.hpp>
#include <gameplay/network/MovementInput.hpp>
#include <gameplay/network/SoldierLean.hpp>

#include <foundry/Network.hpp>
#include <foundry/events/EventBus.hpp>
#include <foundry/game/PlayerBody.hpp>

#include <array>
#include <chrono>
#include <memory>
#include <optional>
#include <vector>

namespace gameplay::network
{
    /// Gameplay+ owns the entire exchange. The campaign provider supplies only the transport and admission list.
    /// All methods and packet handlers run on the title thread.
    class GAMEPLAY_API CampaignRules
    {
    public:
        using Clock = std::chrono::steady_clock; ///< Monotonic time, including time spent on the loading screen.

        /// @param self Identity borrowed from the mod loader until Stop.
        /// @param registry Network directory owned by the runtime.
        /// @param events Context lifetime notifications, including providers loaded after this mod.
        CampaignRules(const foundry::ModIdentity& self, foundry::network::NetworkContextRegistry& registry, foundry::events::EventBus& events);

        /// Listeners refer to this instance throughout its lifetime.
        CampaignRules(const CampaignRules&) = delete;
        /// @return Never replaces an active subscriber.
        CampaignRules& operator=(const CampaignRules&) = delete;

        /// @return Whether a remote campaign owns our rules, including during reconnection.
        bool IsGuest() const noexcept
        {
            return following;
        }

        /// @return Whether the local campaign supplies rules to remote players.
        bool IsHost() const noexcept
        {
            return hosting;
        }

        /// @return Whether the simulation has a local playing seat, including solo.
        bool HasLocalPlayer() const noexcept
        {
            return !hosting || localPlayer;
        }

        /// @return Current host session serial, or zero outside a hosted campaign.
        std::uint64_t GetSession() const noexcept
        {
            return hosting ? session : 0;
        }

        /// @param character Script identity of a live character on the authority.
        /// @param target Current targeting slot of the same character.
        /// @return Host-issued player identity, or zero without a unique admitted assignment.
        std::uint64_t GetPlayer(std::uint64_t character, std::int32_t target) const noexcept;

        /// Inspect the admitted guests' latest views on the authority, without treating allied NPCs as players.
        /// @tparam Test Predicate taking a world-space eye position.
        /// @param test Called at most once per admitted guest on this mission.
        /// @return True only if every such guest has a simulated view and it passes the test.
        template <typename Test>
        bool CheckViews(Test test) const
        {
            if (hosting)
                for (const auto& recipient : recipients)
                    if (recipient.Ticket && (!published || !recipient.Eye || !test(*recipient.Eye)))
                        return false;
            return true;
        }

        /// Called at the loader's normal poll step. Never waits on a socket.
        /// @param mission Native selection on the machine being loaded.
        /// @param now Current time for bounding a stalled request.
        /// @return Whether the loader can proceed to create its weapons.
        bool Prepare(Mission mission, Clock::time_point now);

        /// Finishes a single load, even if the next load is a retry at the same checkpoint.
        /// @param mission Native selection being committed.
        /// @return Matching host decisions, or no override in solo and host games.
        std::optional<Loadout> Commit(Mission mission) noexcept;

        /// Drives pending sends and retries once per frame. No per-frame network traffic while stable.
        /// @param local Current loadout on the host, absent between missions.
        /// @param now Frame time for limiting repeated requests.
        /// @return Current guest reserve rule, independent of local preferences.
        std::optional<bool> Update(std::optional<Loadout> local, Clock::time_point now);

        /// Sends changes immediately and refreshes a held control while admitted.
        /// @param side Signed local input, zero for release.
        /// @param run Whether sprint is held for an eligible stride.
        /// @param now Monotonic time for pacing.
        void SendMovement(std::int8_t side, bool run, Clock::time_point now);

        /// @param source Context issuing a view callback.
        /// @param connection Direct sender serial in that context.
        /// @return Borrowed server state for this simulation step or null outside an admitted mission.
        RemoteMovement* GetMovement(foundry::Identifier source, std::uint64_t connection) noexcept;

        /// Send visual displacement only to peers admitted to this INSANE load.
        /// @param batch Active actors or explicit returns to centre. The sender assigns the ticket and serial.
        void SendPostures(LeanBatch& batch);

        /// @return Guest-only interpolation state. Entries are assigned by local live brain index.
        RemotePoseTable& GetPostures() noexcept
        {
            return postures;
        }

    private:
        /// A reply is bound to a live transport, never a reusable player slot.
        struct Recipient
        {
            foundry::network::Connection Peer;            ///< Weak send handle for this admission.
            std::uint32_t Ticket = 0;                     ///< Last requested load, zero before the first request.
            bool Pending = false;                         ///< Waiting to queue a reply.
            Clock::time_point Next = {};                  ///< Earliest reply under repeated requests.
            RemoteMovement Movement = {};                 ///< Cleared with this admission and on a fresh load.
            std::optional<std::array<float, 3>> Eye = {}; ///< Last simulated eye on this load, including lean.
            foundry::game::PlayerBody Body = {};          ///< Optional assignment from the campaign authority.
        };

        /// @param source Context issuing a view callback.
        /// @param connection Direct sender serial in that context.
        /// @return The current host-side admission for this load, if any.
        Recipient* FindRecipient(foundry::Identifier source, std::uint64_t connection) noexcept;

        /// Rebinds if exactly one campaign is present, including after name reuse.
        void Discover();
        /// Reconciles admission against the provider's current immutable property snapshot.
        void Refresh();
        /// Discards replies from the previous admission without extending the current loader deadline.
        void DropRoute() noexcept;
        /// Ends authority over this machine when the campaign closes or we become the host.
        void ResetGuest() noexcept;
        /// @param mission Native selection whose request must be fresh even for a retry.
        void Request(Mission mission) noexcept;
        /// @param request A client's counter, never a loadout or slot supplied by a client.
        /// @param peer Direct sender for this packet.
        void Receive(const LoadoutRequest& request, const foundry::network::Connection& peer);
        /// @param reply Host decisions for a specific request.
        /// @param peer Direct sender for this packet.
        void Receive(const LoadoutReply& reply, const foundry::network::Connection& peer);

        /// @param input Validated button state, never a position or an angle.
        /// @param peer Direct sender on the current campaign.
        void Receive(const MovementInput& input, const foundry::network::Connection& peer);

        /// @param batch Visual movement supplied by the simulation.
        /// @param peer Direct sender on the selected campaign.
        void Receive(const LeanBatch& batch, const foundry::network::Connection& peer);

        const foundry::ModIdentity& owner;                                    ///< Original loader identity.
        foundry::network::NetworkContextRegistry& directory;                  ///< Borrowed from the runtime.
        foundry::network::NetworkContext context;                             ///< Weak view of the unique campaign.
        std::shared_ptr<const foundry::network::NetworkProperties> admission; ///< Snapshot behind the checked routes.
        std::optional<foundry::network::Connection> server;                   ///< Direct admitted server route on a guest.
        std::vector<Recipient> recipients;                                    ///< Admitted remote players on a host.
        bool following = false;                                               ///< Local preferences cannot take over during a lost link.
        std::optional<Loadout> equipped;                                      ///< A reconnect cannot replace the weapons BLACK already built.
        bool hosting = false;                                                 ///< Serving the authoritative campaign.
        std::uint64_t session = 0;                                            ///< Advances on opening a new hosted campaign.
        bool localPlayer = false;                                             ///< A host can run without a local player.
        std::optional<Loadout> published;                                     ///< Last complete local decision.
        std::optional<Mission> requested;                                     ///< Mission scoped to the current ticket.
        std::optional<Loadout> received;                                      ///< Validated host decision for this ticket.
        std::optional<Clock::time_point> deadline;                            ///< Active only while polling the weapon loader.
        Clock::time_point nextRequest{};                                      ///< Earliest retry if the server did not have the seat yet.
        std::uint32_t attempts = 0;                                           ///< Bounded even when reconnecting outside the loader.
        std::uint32_t ticket = 0;                                             ///< Guest serial, fresh for each load and connection.
        bool queued = false;                                                  ///< TCP accepted the current request.
        Clock::time_point nextMovement{};                                     ///< Next heartbeat while held or retransmitting a release.
        std::uint32_t movementSerial = 0;                                     ///< Per-request sequence for the input stream.
        std::int8_t lastSide = 0;                                             ///< Last direction submitted for send.
        bool lastRun = false;                                                 ///< Last sprint state submitted for send.
        std::uint8_t releases = 0;                                            ///< Remaining redundant neutral samples after letting go.
        RemotePoseTable postures;                                             ///< Drawing offsets local to one loaded mission.
        std::uint32_t poseSerial = 0;                                         ///< Nonzero increasing sequence across all sent groups.
        foundry::network::Subscription poses;                                 ///< Server-authored posture stream.
        foundry::network::Subscription inputs;                                ///< Guest view control packets.
        foundry::network::Subscription requests;                              ///< Typed request listener.
        foundry::network::Subscription replies;                               ///< Typed response listener.
        foundry::events::EventBus::Subscription created;                      ///< Provider registration.
        foundry::events::EventBus::Subscription updated;                      ///< Seat and connection changes.
        foundry::events::EventBus::Subscription removed;                      ///< Provider teardown.
        foundry::events::EventBus::Subscription views;                        ///< Host-simulated views after lean.
        foundry::events::EventBus::Subscription bodies;                       ///< Server character assignments.
    };
}
