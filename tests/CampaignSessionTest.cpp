#include <gameplay/network/CampaignRules.hpp>

#include <foundry/game/PlayerView.hpp>
#include <foundry/network/NetworkService.hpp>
#include <runner/tests/Suite.hpp>

#include <chrono>
#include <format>
#include <stdexcept>
#include <thread>

namespace
{
    using namespace gameplay::network;
    using namespace std::chrono_literals;
    namespace net = foundry::network;

    constexpr foundry::ModIdentity Provider{ "test-campaign", "a", "test_campaign" }; ///< Independent campaign provider.
    constexpr foundry::ModIdentity Mod{ "gameplay-enhancements", "b", "gameplay" };   ///< Same namespace on both endpoints.
    constexpr foundry::Identifier Campaign("foundry:campaign");                       ///< Advertised service.
    constexpr Mission Destination{ 5, 3 };                                            ///< Black Ops or INSANE in Naszran.
    constexpr Loadout Initial{ Destination, Finish::Insane, true, false };            ///< Deliberately finite default.

    /// One runtime with independent identities, event bus, transport and consumer.
    struct Machine
    {
        foundry::events::EventBus Events;      ///< Title-thread dispatch.
        net::NetworkService Network{ Events }; ///< Real sockets on loopback.
        net::NetworkRegistration Session;      ///< Owned by the test provider.
        std::optional<CampaignRules> Rules;    ///< The Gameplay+ consumer.

        /// @param first Whether the provider is loaded before Gameplay+.
        explicit Machine(bool first)
        {
            if (!Network.Attach(Provider) || !Network.Attach(Mod))
                throw std::runtime_error("Cannot attach test identities");
            if (first)
                Open();
            Rules.emplace(Mod, Network.GetContexts(), Events);
            if (!first)
                Open();
        }

        /// Uses a name distinct from any production provider.
        void Open()
        {
            Session = Network.GetContexts().Register(Provider, "room", {
                                                                           .Capabilities = net::Transport::Both,
                                                                           .DefaultTransport = net::Transport::TCP,
                                                                           .Services = { Campaign },
                                                                       })
                          .value();
        }

        /// @return Non-owning view of the current registration.
        net::NetworkContext Room() const noexcept
        {
            return Session.GetContext();
        }

        /// @param host Whether this is the authoritative peer.
        /// @param slot Seat of the single guest.
        /// @param link Direct sender ID in this runtime.
        /// @param admitted Whether version and roster checks passed.
        /// @param dedicated Whether seat zero is reserved for the simulation.
        void Publish(bool host, unsigned slot, std::uint64_t link, bool admitted, bool dedicated)
        {
            net::NetworkProperties data;
            data.Values[Provider.Identify("admitted")] = admitted;
            data.Values[Provider.Identify("dedicated")] = dedicated;
            data.Values[Provider.Identify("members")] = (std::uint64_t{ 1 } << slot) | static_cast<std::uint64_t>(!dedicated);
            data.Values[Provider.Identify("local_slot")] = static_cast<std::uint64_t>(host ? 0u : slot);
            data.Values[Provider.Identify(std::format("connection_{}", host ? slot : 0))] = link;
            Session.Update(std::move(data)).value();
        }
    };

    /// @param paths Negotiated transports for control delivery.
    /// @param dedicated Run with no local player and the highest current seat.
    /// @return Zero when a client follows only the admitted authority for the current attempt.
    int Exercise(bool dedicated, net::Transport paths)
    {
        Machine host(true);
        Machine guest(false);
        const auto start = CampaignRules::Clock::now();
        if (host.Rules->IsHost() || guest.Rules->IsGuest() || !guest.Rules->Prepare(Destination, start) || guest.Rules->Commit(Destination))
            return 1;
        host.Session.Listen({}, paths, dedicated).value();
        auto local = host.Room().GetLocalServer();
        guest.Session.Connect(local->GetEndpoint(), paths).value();
        const auto until = [&](auto done)
        {
            const auto expires = CampaignRules::Clock::now() + 3s;
            while (!done())
            {
                if (CampaignRules::Clock::now() >= expires)
                    return false;
                host.Network.Poll();
                guest.Network.Poll();
                std::this_thread::sleep_for(1ms);
            }
            return true;
        };
        if (!until([&]
        {
            return local->GetClients().size() == 1 && guest.Room().GetState() == net::NetworkState::Connected;
        }))
            return 2;

        const auto visitor = local->GetClients().front();
        const auto client = guest.Room().GetLocalClient();
        const auto guestID = visitor->GetConnection().GetID();
        const auto serverID = client->GetConnection().GetID();
        const unsigned slot = dedicated ? 8 : 1;
        host.Publish(true, slot, guestID, true, dedicated);
        guest.Publish(false, slot, serverID, false, dedicated);
        if (!host.Rules->IsHost() || guest.Rules->IsGuest())
            return 3;
        const auto session = host.Rules->GetSession();
        if (!session || guest.Rules->GetSession())
            return 50;
        guest.Publish(false, slot, serverID + 1, true, dedicated);
        if (guest.Rules->IsGuest())
            return 4;
        guest.Publish(false, slot, serverID, true, dedicated);
        if (!guest.Rules->IsGuest() || guest.Rules->Prepare(Destination, start))
            return 5;

        const auto exchange = [&](Loadout policy)
        {
            const auto now = CampaignRules::Clock::now();
            const auto value = guest.Rules->Update({}, now);
            if (host.Rules->Update(policy, now))
                throw std::runtime_error("Host consumed guest ammunition");
            return value;
        };
        if (!until([&]
        {
            exchange(Initial);
            return guest.Rules->Prepare(Destination, start);
        }) ||
            guest.Rules->Commit(Destination) != Initial)
            return 6;
        if (exchange(Initial) != false)
            return 7;

        const auto input = [&]()
        {
            return host.Rules->GetMovement(host.Room().GetID(), guestID);
        };
        if (!input() || host.Rules->GetMovement({}, guestID) || host.Rules->GetMovement(host.Room().GetID(), guestID + 1) ||
            guest.Rules->GetMovement(guest.Room().GetID(), serverID))
            return 40;
        // Only the accepted authority supplies the lean. Remote slots are local-only.
        auto& poses = guest.Rules->GetPostures();
        poses.Step(39, 901, 0.f, start);
        LeanBatch sample;
        sample.Entries[sample.Count++] = SoldierLean::Make(901, { 0.f, 0.f, gameplay::LeanPose::Reach });
        guest.Rules->SendPostures(sample);
        if (sample.Serial || sample.Ticket)
            return 61;
        if (!until([&]
        {
            host.Rules->SendPostures(sample);
            return poses.Step(39, 901, .1f, CampaignRules::Clock::now())[2] > .419f;
        }))
            return 59;
        if (!sample.Ticket || !sample.Serial || poses.Step(39, 902, .1f, CampaignRules::Clock::now()) != black::Vector3{})
            return 60;

        // The player is stable across deployments. Body slots and connections can be reused.
        foundry::game::PlayerBodyChanged bind;
        bind.Context = host.Room().GetID();
        bind.Connection = guestID;
        bind.Body = { 17, 901, 1, 35 };
        if (host.Rules->GetPlayer(901, 35))
            return 51;
        host.Events.Publish(bind);
        guest.Events.Publish(bind);
        if (host.Rules->GetPlayer(901, 35) != 17 || host.Rules->GetPlayer(902, 35) || host.Rules->GetPlayer(901, 36) ||
            guest.Rules->GetPlayer(901, 35))
            return 52;
        bind.Body = {};
        host.Events.Publish(bind);
        if (host.Rules->GetPlayer(901, 35))
            return 53;
        bind.Body = { 17, 902, 2, 106 };
        host.Events.Publish(bind);
        bind.Connection = guestID + 1;
        bind.Body.Player = 88;
        host.Events.Publish(bind);
        bind.Connection = guestID;
        bind.Context = {};
        host.Events.Publish(bind);
        if (host.Rules->GetPlayer(902, 106) != 17)
            return 54;
        bind.Context = host.Room().GetID();
        bind.Body.Player = 17;
        foundry::game::PlayerViewBuilding view;
        view.Context = host.Room().GetID();
        view.Connection = guestID;
        view.Frame.Position.Direction = { 4.f, 1.5f, -11.f };
        const auto visible = [&]()
        {
            return host.Rules->CheckViews([](const auto& eye)
            {
                return eye[0] == 4.f;
            });
        };
        if (host.Rules->HasLocalPlayer() == dedicated || visible())
            return 43;
        host.Events.Publish(view);
        if (host.Rules->GetPlayer(902, 106))
            return 55;
        view.Placement = bind.Body.Placement;
        host.Events.Publish(bind);
        host.Events.Publish(view);
        if (host.Rules->GetPlayer(902, 106) != 17)
            return 56;
        view.Frame.Position.Direction[0] = -7.f;
        view.Connection = guestID + 1;
        host.Events.Publish(view);
        view.Connection = guestID;
        view.Context = {};
        host.Events.Publish(view);
        if (!visible())
            return 44;
        view.Context = host.Room().GetID();
        host.Events.Publish(view);
        if (visible())
            return 45;
        view.Frame.Position.Direction[0] = 4.f;
        host.Events.Publish(view);
        const auto held = [&](std::int8_t side)
        {
            guest.Rules->SendMovement(side, false, CampaignRules::Clock::now());
            return input()->Direction(7, true, CampaignRules::Clock::now()) == side;
        };
        if (!until([&]
        {
            return held(-1);
        }) ||
            !until([&]
        {
            return held(1);
        }) ||
            !until([&]
        {
            return held(0);
        }))
            return 41;
        for (const bool run : { true, false })
        {
            if (!until([&]
            {
                guest.Rules->SendMovement(0, run, CampaignRules::Clock::now());
                return input()->Running(7, CampaignRules::Clock::now()) == run;
            }))
                return 58;
        }
        input()->Pose.Amount = 1.f;
        auto unlimited = Initial;
        unlimited.Unlimited = true;
        if (!until([&]
        {
            return exchange(unlimited) == true;
        }))
            return 8;

        // A delayed reply for a previous attempt, a guest-authored policy and a datagram are all invalid.
        if (guest.Rules->Prepare(Destination, start))
            return 9;
        guest.Rules->Update({}, start);
        LoadoutReply stale;
        stale.Ticket = 1;
        stale.Rules = unlimited;
        visitor->Send(stale, net::Transport::TCP).value();
        stale.Ticket = 2;
        if (net::Supports(paths, net::Transport::UDP))
            visitor->Send(stale, net::Transport::UDP).value();
        client->Send(stale, net::Transport::TCP).value();
        stale.Rules.Destination.Level = 6;
        visitor->Send(stale, net::Transport::TCP).value();
        const auto drain = CampaignRules::Clock::now() + 40ms;
        if (!until([&]
        {
            return CampaignRules::Clock::now() >= drain;
        }) ||
            guest.Rules->Prepare(Destination, start))
            return 10;
        if (!until([&]
        {
            exchange(Initial);
            return guest.Rules->Prepare(Destination, start);
        }) ||
            guest.Rules->Commit(Destination) != Initial)
            return 11;
        if (!input() || input()->Pose.Amount != 0.f || visible() || host.Rules->GetPlayer(902, 106))
            return 42;

        // Reauthorizing the same socket gets a fresh ticket. A response for a different
        // weapon table cannot change the current reserve policy, even after reconnection.
        guest.Publish(false, slot, serverID, false, dedicated);
        if (!guest.Rules->IsGuest() || exchange(unlimited) != false)
            return 19;
        guest.Publish(false, slot, serverID, true, dedicated);
        auto different = unlimited;
        different.Weapons = Finish::Silver;
        const auto retry = CampaignRules::Clock::now() + 180ms;
        if (!until([&]
        {
            exchange(different);
            return CampaignRules::Clock::now() >= retry;
        }) ||
            exchange(different) != false)
            return 20;
        if (!until([&]
        {
            return exchange(unlimited) == true;
        }))
            return 21;

        // A revoked route must stop all updates, even if the socket and slot are unchanged.
        host.Events.Publish(bind);
        if (host.Rules->GetPlayer(902, 106) != 17 || host.Rules->GetSession() != session)
            return 57;
        host.Publish(true, slot, guestID + 1, true, dedicated);
        if (input() || !visible() || host.Rules->GetPlayer(902, 106))
            return 46;
        if (guest.Rules->Prepare(Destination, start))
            return 12;
        const auto end = CampaignRules::Clock::now() + 150ms;
        if (!until([&]
        {
            exchange(unlimited);
            return CampaignRules::Clock::now() >= end;
        }) ||
            guest.Rules->Prepare(Destination, start))
            return 13;
        // The guest can receive its seat before the server publishes the matching route.
        // A request rejected during that gap must recover without another client-side event.
        host.Publish(true, slot, guestID, true, dedicated);
        if (!until([&]
        {
            exchange(unlimited);
            return guest.Rules->Prepare(Destination, start + 2s);
        }) ||
            guest.Rules->Commit(Destination) != unlimited)
            return 25;
        if (!input() || visible() || host.Rules->GetPlayer(902, 106))
            return 47;
        host.Events.Publish(bind);
        host.Events.Publish(view);
        if (!visible())
            return 48;
        host.Rules->Update({}, CampaignRules::Clock::now());
        if (visible() || host.Rules->GetPlayer(902, 106))
            return 49;
        host.Publish(true, slot, guestID + 1, true, dedicated);
        if (guest.Rules->Prepare(Destination, start))
            return 26;
        // Repeated admission changes cannot move a stalled load's deadline forward.
        guest.Publish(false, slot, serverID, false, dedicated);
        if (guest.Rules->Prepare(Destination, start + 9s))
            return 22;
        guest.Publish(false, slot, serverID, true, dedicated);
        if (!guest.Rules->Prepare(Destination, start + 10s) || guest.Rules->Commit(Destination) != Loadout{ Destination })
            return 14;
        if (guest.Rules->Prepare(Destination, start + 11s))
            return 23;
        if (guest.Rules->Commit({ 1, 0 }) != Loadout{ { 1, 0 } } || exchange(unlimited) != false)
            return 24;
        guest.Session.Reset();
        if (guest.Rules->IsGuest() || guest.Rules->Update({}, start) || guest.Rules->Commit(Destination))
            return 15;
        guest.Open();
        if (guest.Rules->IsGuest() || guest.Rules->Commit(Destination))
            return 16;

        // No provider should be chosen by load order if the service is ambiguous.
        auto extra = host.Network.GetContexts().Register(Provider, "second", { .Services = { Campaign } }).value();
        if (host.Rules->IsHost() || host.Rules->GetSession())
            return 17;
        extra.Reset();
        if (!host.Rules->IsHost() || host.Rules->GetSession() == session)
            return 18;
        return 0;
    }

    /// @return Failure code with separate ranges for listen and dedicated sessions.
    int Run()
    {
        if (const auto result = Exercise(false, net::Transport::Both))
            return result;
        if (const auto result = Exercise(true, net::Transport::Both))
            return 100 + result;
        const auto result = Exercise(false, net::Transport::TCP);
        return result ? 200 + result : 0;
    }
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
