#include <gameplay/WeaponRewards.hpp>

/// @return Zero if difficulty switches are independent and refills preserve larger reserves.
int main()
{
    using gameplay::WeaponRewards;
    using gameplay::WeaponSettings;
    using enum black::Difficulty;
    constexpr auto Row = [](black::Difficulty difficulty, bool insane = false)
    {
        return WeaponRewards::AmmoRow(static_cast<std::uint32_t>(difficulty), insane);
    };
    static_assert(Row(Easy) == WeaponSettings::AmmoEasy);
    static_assert(Row(Normal) == WeaponSettings::AmmoNormal);
    static_assert(Row(Hard) == WeaponSettings::AmmoHard);
    static_assert(Row(BlackOps) == WeaponSettings::AmmoBlackOps);
    static_assert(Row(BlackOps, true) == WeaponSettings::AmmoInsane);
    static_assert(Row(Hard, true) == WeaponSettings::AmmoHard);
    static_assert(!WeaponRewards::AmmoRow(black::DifficultyCount, true));

    constexpr auto Refill = [](std::uint16_t reserve, std::uint32_t capacity, std::uint32_t kind = 3)
    {
        black::Inventory inventory{};
        inventory.Ammo[3] = reserve;
        black::WeaponOptics settings{};
        settings.AmmoKind = kind;
        settings.MagazineSize = capacity;
        return WeaponRewards::NeedsRefill(inventory, settings);
    };
    static_assert(Refill(0, 12));
    static_assert(Refill(11, 12));
    static_assert(!Refill(12, 12));
    static_assert(!Refill(180, 95));
    static_assert(!Refill(0, 0));
    static_assert(!Refill(0, 65536));
    static_assert(!Refill(0, 12, 10));

    black::CampaignProgress progress{};
    const auto open = [&progress](WeaponSettings::Row row)
    {
        return WeaponRewards::IsUnlocked(&progress, row);
    };
    for (auto& missions : progress.Missions)
    {
        for (auto& mission : missions)
            mission.Result = black::MissionResult::Unplayed;
    }
    for (const auto difficulty : { Easy, Normal, Hard })
        progress.Missions[static_cast<std::size_t>(difficulty)].front().Unlocked = 1;
    if (WeaponRewards::IsUnlocked(nullptr, WeaponSettings::AmmoEasy) || open(WeaponSettings::Silver) || open(WeaponSettings::Golden) ||
        open(WeaponSettings::AmmoEasy) || open(WeaponSettings::AmmoNormal) || open(WeaponSettings::AmmoHard) ||
        open(WeaponSettings::AmmoBlackOps) || open(WeaponSettings::AmmoInsane))
        return 1;

    auto& normal = progress.Missions[static_cast<std::size_t>(Normal)];
    normal.back().Result = black::MissionResult::Completed;
    if (open(WeaponSettings::AmmoNormal))
        return 2;
    normal.back().Result = black::MissionResult::TargetMet;
    if (!open(WeaponSettings::Silver) || !open(WeaponSettings::AmmoEasy) || !open(WeaponSettings::AmmoNormal) || open(WeaponSettings::AmmoHard))
        return 3;
    progress.Missions[static_cast<std::size_t>(Hard)][1].Result = black::MissionResult::TargetMet;
    if (!open(WeaponSettings::AmmoInsane) || open(WeaponSettings::AmmoBlackOps) || open(WeaponSettings::AmmoHard))
        return 4;
    progress.Missions[static_cast<std::size_t>(Hard)].back().Result = black::MissionResult::TargetMet;
    progress.Missions[static_cast<std::size_t>(BlackOps)].front().Unlocked = 1;
    if (!open(WeaponSettings::AmmoHard) || !open(WeaponSettings::AmmoBlackOps))
        return 5;
    gameplay::InsaneMissions missions = {};
    if (!open(WeaponSettings::Golden) || !WeaponRewards::CanUseGold(progress, missions, true) || WeaponRewards::CanUseGold(progress, missions, false))
        return 6;
    auto& hard = progress.Missions[static_cast<std::size_t>(Hard)];
    for (auto& mission : hard)
        mission.Result = black::MissionResult::TargetMet;
    for (auto& mission : missions)
        mission.Result = black::MissionResult::Completed;
    if (!WeaponRewards::CanUseGold(progress, missions, false))
        return 7;
    for (auto& mission : missions)
    {
        mission.Result = black::MissionResult::Attempted;
        if (WeaponRewards::CanUseGold(progress, missions, false))
            return 8;
        mission.Result = black::MissionResult::TargetMet;
    }
    hard.front().Result = black::MissionResult::Completed;
    if (WeaponRewards::CanUseGold(progress, missions, false))
        return 9;
    return 0;
}
