#include <gameplay/network/CampaignRules.hpp>

#include <foundry/Logger.hpp>
#include <foundry/game/PlayerView.hpp>

#include <algorithm>
#include <bit>
#include <format>
#include <utility>

namespace gameplay::network
{
    namespace net = foundry::network;

    namespace
    {
        constexpr foundry::Identifier Service{ "foundry:campaign" };     ///< Independent of the providing mod.
        constexpr auto LoadingLimit = std::chrono::seconds(10);          ///< Never strand the loader on a vanished authority.
        constexpr auto RequestInterval = std::chrono::milliseconds(500); ///< The two ends can publish admission on different frames.
        constexpr auto RequestLimit = LoadingLimit / RequestInterval;    ///< Keep the same bound during an in-game reconnect.
        constexpr auto ReplyInterval = std::chrono::milliseconds(100);   ///< Bound replies even to a noisy client.

        /// @param route Admitted connection supporting at least the loadout exchange.
        /// @return The low-latency path, or the ordered path on a TCP-only provider.
        net::Transport InputPath(const net::Connection& route) noexcept
        {
            return net::Supports(route.GetTransports(), net::Transport::UDP) ? net::Transport::UDP : net::Transport::TCP;
        }

        /// @param properties Active provider's snapshot.
        /// @param space Namespace of the provider, obtained from the registered name.
        /// @param name Property local to the provider.
        /// @return Unsigned value, or zero for an absent or incorrectly typed field.
        std::uint64_t Number(const net::NetworkProperties& properties, std::string_view space, std::string_view name) noexcept
        {
            const auto* value = properties.Get<std::uint64_t>(foundry::Identifier(space, name));
            return value ? *value : 0;
        }
    }

    CampaignRules::CampaignRules(const foundry::ModIdentity& self, foundry::network::NetworkContextRegistry& registry, foundry::events::EventBus& events) :
        owner(self),
        directory(registry)
    {
        created = events.Subscribe<net::NetworkContextCreated>([this](const auto& event)
        {
            if (event.Context.HasService(Service))
                Discover();
        });
        updated = events.Subscribe<net::NetworkContextUpdated>([this](const auto& event)
        {
            if (context && event.Context.GetID() == context.GetID())
                Refresh();
        });
        removed = events.Subscribe<net::NetworkContextRemoved>([this](const auto&)
        {
            if (!context)
                Discover();
        });
        // Lean adjusts the simulation's eye at order zero. Keep just the coordinates for
        // the current admission, never a borrowed frame or a player-supplied position.
        views = events.Subscribe<foundry::game::PlayerViewBuilding>([this](const auto& view)
        {
            if (auto* recipient = FindRecipient(view.Context, view.Connection))
            {
                recipient->Eye = view.Frame.Position.Direction;
                if (recipient->Body.Placement != view.Placement)
                    recipient->Body = {};
            }
        }, 100);
        bodies = events.Subscribe<foundry::game::PlayerBodyChanged>([this](const auto& change)
        {
            if (auto* recipient = FindRecipient(change.Context, change.Connection))
                recipient->Body = change.Body;
        });
        Discover();
    }

    void CampaignRules::Discover()
    {
        auto next = directory.FindService(Service);
        if (context && next && context.GetID() == next.GetID())
            return;
        poses.Reset();
        inputs.Reset();
        requests.Reset();
        replies.Reset();
        ResetGuest();
        recipients.clear();
        hosting = false;
        published.reset();
        admission.reset();
        context = std::move(next);
        if (!context)
            return;
        const auto listen = [this](const auto& message, const net::Connection& peer, net::Transport via)
        {
            if (via != net::Transport::TCP || peer.IsLocal() || !peer.IsConnected())
                return;
            if (context.GetProperties() != admission)
                Refresh();
            Receive(message, peer);
        };
        const auto realtime = [this](const auto& message, const net::Connection& peer, net::Transport via)
        {
            if (peer.IsLocal() || !peer.IsConnected() || via != InputPath(peer))
                return;
            if (context.GetProperties() != admission)
                Refresh();
            Receive(message, peer);
        };
        auto input = context.GetPacketListener().Register<MovementInput>(owner, realtime);
        auto pose = context.GetPacketListener().Register<LeanBatch>(owner, realtime);
        auto request = context.GetPacketListener().Register<LoadoutRequest>(owner, listen);
        auto reply = context.GetPacketListener().Register<LoadoutReply>(owner, listen);
        if (!request || !reply || !input || !pose)
        {
            foundry::Logger::Error("gameplay: cannot register the campaign packets");
            context = {};
            return;
        }
        poses = std::move(*pose);
        inputs = std::move(*input);
        requests = std::move(*request);
        replies = std::move(*reply);
        Refresh();
    }

    void CampaignRules::DropRoute() noexcept
    {
        postures.Reset();
        server.reset();
        received.reset();
        queued = false;
    }

    void CampaignRules::ResetGuest() noexcept
    {
        DropRoute();
        following = false;
        deadline.reset();
        requested.reset();
        equipped.reset();
    }

    void CampaignRules::Refresh()
    {
        admission = context.GetProperties();
        const auto name = context.GetName();
        const auto space = std::string_view(name).substr(0, name.find(':'));
        const auto* admitted = admission ? admission->Get<bool>(foundry::Identifier(space, "admitted")) : nullptr;
        if (!admitted || !*admitted)
        {
            hosting = false;
            published.reset();
            recipients.clear();
            DropRoute();
            return;
        }

        auto members = Number(*admission, space, "members");
        const auto local = context.GetLocalServer();
        if (local && !hosting)
            ++session;
        hosting = local != nullptr;
        if (!local)
        {
            recipients.clear();
            published.reset();
            const auto slot = Number(*admission, space, "local_slot");
            const auto id = Number(*admission, space, "connection_0");
            const auto client = context.GetLocalClient();
            if (!slot || slot >= 64 || !(members & (std::uint64_t{ 1 } << slot)) || !id || !client ||
                client->GetConnection().GetID() != id || !client->GetConnection().IsConnected())
            {
                DropRoute();
                return;
            }
            if (!server || server->GetID() != id)
            {
                DropRoute();
                server = client->GetConnection();
                following = true;
                if (requested)
                    Request(*requested);
            }
            return;
        }

        ResetGuest();
        // The simulation on a dedicated server has no playing seat. In either case route zero is local.
        localPlayer = (members & 1) != 0;
        members &= ~std::uint64_t{ 1 };
        std::vector<Recipient> active;
        const auto clients = local->GetClients();
        active.reserve(std::min(clients.size(), static_cast<std::size_t>(std::popcount(members))));
        for (; members; members &= members - 1)
        {
            const auto id = Number(*admission, space, std::format("connection_{}", std::countr_zero(members)));
            if (!id || std::ranges::any_of(active, [id](const auto& entry)
            {
                return entry.Peer.GetID() == id;
            }))
                continue;
            const auto peer = std::ranges::find_if(clients, [id](const auto& client)
            {
                return client->GetConnection().GetID() == id;
            });
            if (peer == clients.end() || !(*peer)->GetConnection().IsConnected())
                continue;
            const auto known = std::ranges::find_if(recipients, [id](const auto& entry)
            {
                return entry.Peer.GetID() == id;
            });
            if (known != recipients.end())
                active.push_back(*known);
            else
                active.push_back({ (*peer)->GetConnection() });
        }
        recipients = std::move(active);
    }

    void CampaignRules::Receive(const LoadoutRequest& request, const foundry::network::Connection& peer)
    {
        for (auto& recipient : recipients)
        {
            if (recipient.Peer.GetID() == peer.GetID())
            {
                if (recipient.Ticket != request.Ticket)
                {
                    recipient.Movement = {};
                    recipient.Eye.reset();
                    recipient.Body = {};
                }
                recipient.Ticket = request.Ticket;
                recipient.Pending = true;
                return;
            }
        }
    }

    void CampaignRules::Receive(const LoadoutReply& reply, const foundry::network::Connection& peer)
    {
        if (!server || peer.GetID() != server->GetID() || !queued || ticket != reply.Ticket || requested != reply.Rules.Destination)
            return;
        // Ammo can change in play. A finish or difficulty change requires a fresh loader request.
        if ((!deadline && equipped && !equipped->SameWeapons(reply.Rules)) || (received && !received->SameWeapons(reply.Rules)))
            return;
        received = reply.Rules;
    }

    void CampaignRules::Receive(const MovementInput& input, const foundry::network::Connection& peer)
    {
        if (!hosting || !published)
            return;
        for (auto& recipient : recipients)
        {
            if (recipient.Peer.GetID() == peer.GetID() && recipient.Ticket == input.Ticket)
            {
                recipient.Movement.Receive(input, Clock::now());
                return;
            }
        }
    }

    void CampaignRules::Receive(const LeanBatch& batch, const foundry::network::Connection& peer)
    {
        if (!server || !following || server->GetID() != peer.GetID() || !queued || deadline || !received || !equipped ||
            ticket != batch.Ticket || equipped->Weapons != Finish::Insane)
            return;
        postures.Receive(batch, Clock::now());
    }

    void CampaignRules::SendPostures(LeanBatch& batch)
    {
        if (!hosting || !published || published->Weapons != Finish::Insane || !batch.Count)
            return;
        if (!++poseSerial)
            ++poseSerial;
        batch.Serial = poseSerial;
        for (auto& recipient : recipients)
        {
            if (!recipient.Ticket || recipient.Pending || !recipient.Peer.IsConnected())
                continue;
            batch.Ticket = recipient.Ticket;
            // Each moving actor is refreshed independently. Never stall the simulation
            // for a dropped visual sample or schedule a retry behind newer poses.
            static_cast<void>(recipient.Peer.Send(batch, InputPath(recipient.Peer)));
        }
    }

    void CampaignRules::SendMovement(std::int8_t side, bool run, Clock::time_point now)
    {
        if (!server || !received || !equipped || deadline || !queued || (side == lastSide && lastRun == run && ((!side && !run && !releases) || now < nextMovement)))
            return;
        MovementInput input;
        input.Ticket = ticket;
        if (!++movementSerial)
            ++movementSerial;
        input.Serial = movementSerial;
        input.Side = side;
        input.Run = run;
        const auto via = InputPath(*server);
        const bool sent = server->Send(input, via).has_value();
        if (side || run)
            releases = via == net::Transport::UDP ? 2 : 1;
        else if (sent && releases)
            --releases;
        lastSide = side;
        lastRun = run;
        nextMovement = now + RemoteMovement::Interval;
    }

    std::uint64_t CampaignRules::GetPlayer(std::uint64_t character, std::int32_t target) const noexcept
    {
        if (!hosting || !published || !character || target < 0)
            return 0;
        std::uint64_t player = 0;
        for (const auto& recipient : recipients)
        {
            const auto& body = recipient.Body;
            if (!recipient.Ticket || !body.Placement || body.Character != character || body.Target != target)
                continue;
            if (player || !recipient.Peer.IsConnected())
                return 0;
            player = body.Player;
        }
        return player;
    }

    RemoteMovement* CampaignRules::GetMovement(foundry::Identifier source, std::uint64_t connection) noexcept
    {
        auto* recipient = FindRecipient(source, connection);
        return recipient ? &recipient->Movement : nullptr;
    }

    CampaignRules::Recipient* CampaignRules::FindRecipient(foundry::Identifier source, std::uint64_t connection) noexcept
    {
        if (hosting && published && context.GetID() == source)
            for (auto& recipient : recipients)
                if (recipient.Peer.GetID() == connection && recipient.Ticket)
                    return &recipient;
        return nullptr;
    }

    void CampaignRules::Request(Mission mission) noexcept
    {
        postures.Reset();
        movementSerial = 0;
        nextMovement = {};
        releases = 0;
        lastSide = 0;
        lastRun = false;
        requested = mission;
        attempts = 0;
        received.reset();
        queued = false;
        if (!++ticket)
            ++ticket;
    }

    bool CampaignRules::Prepare(Mission mission, Clock::time_point now)
    {
        if (!following || !mission.IsValid())
            return true;
        if (!deadline || requested != mission)
        {
            Request(mission);
            deadline = now + LoadingLimit;
        }
        if (!received && now >= *deadline)
        {
            foundry::Logger::Error("gameplay: no host loadout for level {}, starting with rewards disabled", mission.Level);
            received = Loadout{ mission };
        }
        return received.has_value();
    }

    std::optional<Loadout> CampaignRules::Commit(Mission mission) noexcept
    {
        deadline.reset();
        if (!following)
            return {};
        if (requested != mission)
        {
            requested.reset();
            received.reset();
            queued = false;
        }
        equipped = received.value_or(Loadout{ mission });
        return equipped;
    }

    std::optional<bool> CampaignRules::Update(std::optional<Loadout> local, Clock::time_point now)
    {
        if (following)
        {
            if (!received && requested && server && attempts < RequestLimit && (!attempts || now >= nextRequest) &&
                (!deadline || now < *deadline) && server->IsConnected())
            {
                LoadoutRequest request;
                request.Ticket = ticket;
                // A prior send can still be answered if the transport is full on this attempt.
                if (server->Send(request, net::Transport::TCP))
                    queued = true;
                nextRequest = now + RequestInterval;
                ++attempts;
            }
            if (received && !deadline && equipped)
                return received->Unlimited;
            return false;
        }
        if (!hosting)
            return {};
        if (local && !local->IsValid())
            local.reset();
        const bool changed = published != local;
        published = local;
        if (!published)
        {
            if (changed)
                for (auto& recipient : recipients)
                {
                    recipient.Movement = {};
                    recipient.Eye.reset();
                    recipient.Body = {};
                }
            return {};
        }
        for (auto& recipient : recipients)
        {
            if (!recipient.Ticket)
                continue;
            recipient.Pending |= changed;
            if (!recipient.Pending || now < recipient.Next || !recipient.Peer.IsConnected())
                continue;
            LoadoutReply reply;
            reply.Ticket = recipient.Ticket;
            reply.Rules = *published;
            recipient.Pending = !recipient.Peer.Send(reply, net::Transport::TCP);
            recipient.Next = now + ReplyInterval;
        }
        return {};
    }
}
