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
    return 0;
}
