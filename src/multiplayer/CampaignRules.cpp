#include <gameplay/multiplayer/CampaignRules.hpp>

namespace gameplay::network
{
    CampaignRules::CampaignRules(multiplayer::API& service) noexcept :
        network(service)
    {
    }

    std::optional<Loadout> CampaignRules::Decode(multiplayer::Bytes data, const multiplayer::Player& host) noexcept
    {
        if (!host.Ready || !host.InMission || !host.Unit || !host.Stage || host.Difficulty > 3 || host.Variant > 1)
            return {};
        if ((data.size() != 7 || data[0] != 1) && (data.size() != 8 || data[0] != 2))
            return {};
        if (data[1] != host.Load || data[2] != host.Level || data[3] != host.Stage || data[4] != host.Difficulty ||
            data[5] > 1 || data[6] > 1 || (data[5] && host.Difficulty != 3) || (data.size() == 8 && data[7] > 1))
            return {};
        const bool gold = data.size() == 8 && data[7];
        if ((gold && data[5]) || ((gold || data[5]) && host.Variant))
            return {};
        return Loadout{ data[5] != 0, gold, host.Variant != 0 };
    }

    std::optional<bool> CampaignRules::Match(multiplayer::Bytes data, const multiplayer::Player& host, const multiplayer::Player& local, bool insane) noexcept
    {
        const auto loadout = Decode(data, host);
        if (!loadout || loadout->Insane != insane || !local.Ready || !local.InMission || host.Level != local.Level ||
            !local.Unit || host.Difficulty != local.Difficulty)
            return {};
        // Reserve rules belong to the mission even while the players straddle a streaming gate.
        return data[6] != 0;
    }

    bool CampaignRules::IsActive() const noexcept
    {
        const auto room = network.GetRoom();
        return room.Mode == multiplayer::Role::Host || room.Mode == multiplayer::Role::Guest;
    }

    bool CampaignRules::Prepare(const multiplayer::Player& host, bool final) noexcept
    {
        const auto loadout = Decode(network.GetValue(Channel), host);
        if (!loadout && !final)
            return false;
        owner = network.GetParticipant(0);
        level = host.Level;
        difficulty = host.Difficulty;
        retail = !loadout;
        prepared = loadout.value_or(Loadout{ false, false, host.Variant != 0 });
        return true;
    }

    std::optional<Loadout> CampaignRules::GetLoadout(std::uint8_t requested, std::uint32_t mode) const noexcept
    {
        if (!owner || owner != network.GetParticipant(0) || network.GetRoom().Mode != multiplayer::Role::Guest || requested != level || mode != difficulty)
            return {};
        return prepared;
    }

    std::optional<bool> CampaignRules::Update(bool insane, bool unlimited, bool gold) noexcept
    {
        const auto room = network.GetRoom();
        const auto* local = network.GetPlayer(room.Local);
        if (room.Mode == multiplayer::Role::Host)
        {
            if (local && local->Ready && local->InMission)
            {
                const std::array<std::uint8_t, 8> data = { 2, local->Load, local->Level, local->Stage, local->Difficulty,
                                                           static_cast<std::uint8_t>(insane), static_cast<std::uint8_t>(unlimited),
                                                           static_cast<std::uint8_t>(gold) };
                published = network.Publish(Channel, data);
            }
            else if (published)
            {
                network.Publish(Channel, {});
                published = false;
            }
        }
        else if (room.Mode == multiplayer::Role::Guest && local && local->Ready && local->InMission && local->Unit)
        {
            const auto source = network.GetParticipant(0);
            const auto* host = network.GetPlayer(0);
            const auto data = network.GetValue(Channel);
            if (host)
            {
                auto policy = Match(data, *host, *local, insane);
                if (policy)
                    retail = false;
                // Without Gameplay+ the host's SilverWeapons flag controls both
                // the textures and the replenishment branches in BLACK.
                else if (retail && data.empty() && !insane && host->Ready && host->InMission && host->Unit && host->Level == local->Level && host->Difficulty == local->Difficulty && GetLoadout(local->Level, local->Difficulty))
                    policy = host->Variant != 0;

                if (policy)
                {
                    reserves = Reserves{ source, host->Load, local->Load, local->Level, local->Difficulty, insane, *policy };
                    return policy;
                }
            }
            // Pose and value samples expire separately. A short gap in either
            // stream must not let the guest refill from a different local rule.
            if (source && reserves && source == reserves->Owner && local->Load == reserves->Local && local->Level == reserves->Level &&
                local->Difficulty == reserves->Difficulty && insane == reserves->Insane &&
                (!host || (data.empty() && host->Ready && host->InMission && host->Load == reserves->Remote &&
                           host->Level == local->Level && host->Difficulty == local->Difficulty)))
                return reserves->Unlimited;
        }
        reserves.reset();
        return {};
    }
}
