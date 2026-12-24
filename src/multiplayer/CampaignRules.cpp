#include <gameplay/multiplayer/CampaignRules.hpp>

namespace gameplay::network
{
    CampaignRules::CampaignRules(multiplayer::API& service) noexcept :
        network(service)
    {
    }

    std::optional<bool> CampaignRules::Match(multiplayer::Bytes data, const multiplayer::Player& host, const multiplayer::Player& local, bool insane) noexcept
    {
        if (data.size() != 7 || data[0] != 1 || data[1] != host.Load || data[2] != host.Level || data[3] != host.Stage ||
            data[4] != host.Difficulty || data[5] != insane || data[6] > 1)
            return {};
        if (!host.Ready || !host.InMission || !local.Ready || !local.InMission || host.Level != local.Level ||
            !host.Unit || host.Unit != local.Unit || host.Difficulty != local.Difficulty)
            return {};
        return data[6] != 0;
    }

    bool CampaignRules::IsActive() const noexcept
    {
        return network.GetRoom().Mode != multiplayer::Role::Offline;
    }

    std::optional<bool> CampaignRules::Update(bool insane, bool unlimited) noexcept
    {
        const auto room = network.GetRoom();
        const auto* local = network.GetPlayer(room.Local);
        if (room.Mode == multiplayer::Role::Host)
        {
            if (local && local->Ready && local->InMission)
            {
                const std::array<std::uint8_t, 7> data = { 1, local->Load, local->Level, local->Stage, local->Difficulty, static_cast<std::uint8_t>(insane), static_cast<std::uint8_t>(unlimited) };
                published = network.Publish(Channel, data);
            }
            else if (published)
            {
                network.Publish(Channel, {});
                published = false;
            }
        }
        else if (room.Mode == multiplayer::Role::Guest && local)
        {
            if (const auto* host = network.GetPlayer(0))
                return Match(network.GetValue(Channel), *host, *local, insane);
        }
        return {};
    }
}
