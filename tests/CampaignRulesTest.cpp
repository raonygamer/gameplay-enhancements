#include <gameplay/multiplayer/CampaignRules.hpp>
#include <runner/tests/Suite.hpp>

/// @return Zero if only matching host policies reach a guest.
static int Run()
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
    if (CampaignRules::Match(data, host, guest, true) != false)
        return 8;
    guest.Unit = guest.Stage = 2;
    if (CampaignRules::Match(data, host, guest, true) != false)
        return 9;
    host.Unit = guest.Unit = 0;
    if (CampaignRules::Match(data, host, guest, true))
        return 10;
    host.Unit = guest.Unit = 2;
    ++host.Load;
    if (CampaignRules::Match(data, host, guest, true))
        return 11;
    std::array<std::uint8_t, 8> policy = { 2, 8, 5, 1, 3, 0, 1, 1 };
    auto loadout = CampaignRules::Decode(policy, host);
    if (!loadout || !loadout->Gold || loadout->Insane || loadout->Silver || !CampaignRules::Match(policy, host, guest, false).value_or(false))
        return 12;
    for (std::size_t size = 0; size < policy.size(); ++size)
        if (CampaignRules::Decode(multiplayer::Bytes(policy).first(size), host))
            return 13;
    for (auto& field : policy)
    {
        const auto saved = field;
        field = 255;
        if (CampaignRules::Decode(policy, host))
            return 14;
        field = saved;
    }
    host.Variant = 1;
    if (CampaignRules::Decode(policy, host))
        return 15;
    policy[7] = 0;
    loadout = CampaignRules::Decode(policy, host);
    if (!loadout || !loadout->Silver || loadout->Gold)
        return 16;
    host.Variant = 0;
    policy[5] = 1;
    loadout = CampaignRules::Decode(policy, host);
    if (!loadout || !loadout->Insane || loadout->Gold || loadout->Silver)
        return 17;
    policy[7] = 1;
    if (CampaignRules::Decode(policy, host))
        return 18;
    policy[7] = 0;
    host.Difficulty = policy[4] = 1;
    return CampaignRules::Decode(policy, host) ? 19 : 0;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
