#include <gameplay/multiplayer/CampaignRules.hpp>

/// @return Zero if only matching host policies reach a guest.
int main()
{
    using gameplay::network::CampaignRules;
    multiplayer::Player host = {};
    host.Ready = host.InMission = 1;
    host.Load = 7;
    host.Level = 5;
    host.Stage = 1;
    host.Unit = 1;
    host.Difficulty = 3;
    auto guest = host;
    guest.Load = 8;
    std::array<std::uint8_t, 7> data = { 1, 7, 5, 1, 3, 1, 1 };
    if (CampaignRules::Match(data, host, guest, true) != true || CampaignRules::Match(data, host, guest, false))
        return 1;
    data[6] = 0;
    if (CampaignRules::Match(data, host, guest, true) != false)
        return 2;
    for (std::size_t length = 0; length < data.size(); ++length)
        if (CampaignRules::Match(multiplayer::Bytes(data).first(length), host, guest, true))
            return 3;
    for (auto& field : data)
    {
        const auto value = field;
        field = 255;
        if (CampaignRules::Match(data, host, guest, true))
            return 4;
        field = value;
    }
    guest.Level = 1;
    if (CampaignRules::Match(data, host, guest, true))
        return 5;
    guest = host;
    guest.Difficulty = 0;
    if (CampaignRules::Match(data, host, guest, true))
        return 6;
    guest = host;
    guest.Ready = 0;
    if (CampaignRules::Match(data, host, guest, true))
        return 7;
    guest = host;
    // A guest joining in unit two starts there, even if the host started in unit one.
    host.Unit = 2;
    if (CampaignRules::Match(data, host, guest, true))
        return 8;
    guest.Unit = guest.Stage = 2;
    if (CampaignRules::Match(data, host, guest, true) != false)
        return 9;
    host.Unit = guest.Unit = 0;
    if (CampaignRules::Match(data, host, guest, true))
        return 10;
    host.Unit = guest.Unit = 2;
    ++host.Load;
    return CampaignRules::Match(data, host, guest, true).has_value() ? 11 : 0;
}
