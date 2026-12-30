#include <gameplay/FireCycle.hpp>
#include <gameplay/WeaponRewards.hpp>
#include <runner/tests/Suite.hpp>

#include <cmath>

/// @return Zero if difficulty switches are independent and refills preserve larger reserves.
static int Run()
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

    constexpr auto Gold = [](std::uint32_t rounds, float interval)
    {
        black::WeaponOptics settings{};
        settings.MagazineSize = rounds;
        settings.Player.ShotInterval = interval;
        settings.Player.Damage = 32.f;
        settings.AI.ShotInterval = .15f;
        settings.AmmoKind = 3;
        WeaponRewards::ApplyGold(settings);
        return settings;
    };
    constexpr auto Glock = Gold(12, .3f);
    static_assert(Glock.MagazineSize == 15 && Glock.Player.ShotInterval == .3f / 1.33f);
    static_assert(Glock.AI.ShotInterval == .15f / 1.33f && Glock.Player.Damage == 32.f && Glock.AmmoKind == 3);
    static_assert(Gold(10, .071f).MagazineSize == 15 && Gold(10, .071f).Player.ShotInterval == .071f / 1.33f);
    static_assert(Gold(30, .1f).MagazineSize == 40);

    static_assert(Gold(1, 3.599f).MagazineSize == 1 && Gold(1, 3.599f).Player.ShotInterval == 3.599f / 1.33f);
    static_assert(Gold(5, 1.999f).MagazineSize == 10);
    static_assert(Gold(6, 1.315f).MagazineSize == 10);
    static_assert(Gold(95, .068f).MagazineSize == 130);
    static_assert(Gold(80, .05f).MagazineSize == 110);
    static_assert(Gold(150, .1f).MagazineSize == 200);

    using Mode = WeaponRewards::Gold;
    constexpr auto Pistol = *black::ResourceKey::Encode("BG1_GK1");
    static_assert(!WeaponRewards::HasBonus(Mode::Off, true, Pistol));
    static_assert(WeaponRewards::HasBonus(Mode::Player, true, Pistol));
    static_assert(!WeaponRewards::HasBonus(Mode::Player, false, Pistol));
    static_assert(!WeaponRewards::HasBonus(Mode::Player, true, 0));
    static_assert(WeaponRewards::HasBonus(Mode::Player, true, *black::ResourceKey::Encode("BG1_AK1")));
    static_assert(WeaponRewards::HasBonus(Mode::Player, true, *black::ResourceKey::Encode("BG1_RPG")));
    static_assert(!WeaponRewards::HasBonus(Mode::Player, false, *black::ResourceKey::Encode("BG1_M16")));
    static_assert(!WeaponRewards::HasBonus(Mode::Player, true, *black::ResourceKey::Encode("BG1_ARM")));
    static_assert(WeaponRewards::HasBonus(Mode::Everyone, true, 0));
    static_assert(WeaponRewards::HasBonus(Mode::Everyone, false, 0));
    static_assert(WeaponRewards::HasBonus(Mode::Everyone, false, Pistol));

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
    if (WeaponRewards::IsUnlocked(nullptr, WeaponSettings::AmmoEasy) || open(WeaponSettings::M16A2) || open(WeaponSettings::Silver) || open(WeaponSettings::Golden) ||
        open(WeaponSettings::AmmoEasy) || open(WeaponSettings::AmmoNormal) || open(WeaponSettings::AmmoHard) ||
        open(WeaponSettings::AmmoBlackOps) || open(WeaponSettings::AmmoInsane))
        return 1;

    auto& normal = progress.Missions[static_cast<std::size_t>(Normal)];
    normal.back().Result = black::MissionResult::Completed;
    if (open(WeaponSettings::AmmoNormal))
        return 2;
    normal.back().Result = black::MissionResult::TargetMet;
    if (open(WeaponSettings::M16A2) || !open(WeaponSettings::Silver) || !open(WeaponSettings::AmmoEasy) || !open(WeaponSettings::AmmoNormal) || open(WeaponSettings::AmmoHard))
        return 3;
    progress.Missions[static_cast<std::size_t>(Hard)][1].Result = black::MissionResult::TargetMet;
    if (!open(WeaponSettings::M16A2) || !open(WeaponSettings::AmmoInsane) || open(WeaponSettings::AmmoBlackOps) || open(WeaponSettings::AmmoHard))
        return 4;
    progress.Missions[static_cast<std::size_t>(Hard)].back().Result = black::MissionResult::TargetMet;
    progress.Missions[static_cast<std::size_t>(BlackOps)].front().Unlocked = 1;
    if (!open(WeaponSettings::AmmoHard) || !open(WeaponSettings::AmmoBlackOps))
        return 5;
    gameplay::InsaneMissions missions = {};
    if (!open(WeaponSettings::Golden) || WeaponRewards::ClearedInsane(progress, missions))
        return 6;
    auto& hard = progress.Missions[static_cast<std::size_t>(Hard)];
    for (auto& mission : hard)
        mission.Result = black::MissionResult::TargetMet;
    for (auto& mission : missions)
        mission.Result = black::MissionResult::Completed;
    if (!WeaponRewards::ClearedInsane(progress, missions))
        return 7;
    for (auto& mission : missions)
    {
        mission.Result = black::MissionResult::Attempted;
        if (WeaponRewards::ClearedInsane(progress, missions))
            return 8;
        mission.Result = black::MissionResult::TargetMet;
    }
    hard.front().Result = black::MissionResult::Completed;
    if (WeaponRewards::ClearedInsane(progress, missions))
        return 9;
    black::CampaignProgress rifle{};
    auto& ops = rifle.Missions[static_cast<std::size_t>(BlackOps)];
    ops.front().Unlocked = 1;
    if (!WeaponRewards::IsUnlocked(&rifle, WeaponSettings::M16A2))
        return 10;
    ops.front().Unlocked = 0;
    ops.back().Result = black::MissionResult::Completed;
    if (WeaponRewards::IsUnlocked(&rifle, WeaponSettings::M16A2))
        return 11;
    ops.back().Result = black::MissionResult::TargetMet;
    if (!WeaponRewards::IsUnlocked(&rifle, WeaponSettings::M16A2))
        return 12;
    gameplay::FireCycle cycle;
    black::AnimationPalette clip{};
    clip.Frames = 20.f;
    constexpr float Step = 1.f / 30.f;
    float delta = Step;
    cycle.Advance(1, 0, 14, Glock.Player.ShotInterval, 1.33f, clip, delta);
    if (delta != Step * 1.33f)
        return 13;
    clip.Cursor = 17.f;
    delta = Step;
    cycle.Advance(1, 0, 14, Glock.Player.ShotInterval, 1.33f, clip, delta);
    if (clip.Cursor != 17.f)
        return 14;
    delta = Step;
    cycle.Advance(1, 0, 13, Glock.Player.ShotInterval, 1.33f, clip, delta);
    if (clip.Cursor != 0.f)
        return 15;
    clip.Cursor = 8.f;
    delta = Step;
    cycle.Advance(2, 0, 3, Glock.Player.ShotInterval, 1.33f, clip, delta);
    if (clip.Cursor != 8.f)
        return 16;
    clip.Frames = 122.f;
    delta = Step;
    cycle.Advance(2, 0, 2, .071f / 1.33f, 1.33f, clip, delta);
    if (clip.Cursor != 8.f || delta != Step * 1.33f)
        return 17;
    delta = Step;
    cycle.Advance(2, 0, 1, .071f, 1.f, clip, delta);
    if (clip.Cursor != 8.f || delta != Step)
        return 18;
    // The AK and M249 use different authored impulses. At 30 FPS
    // the upgraded AK actually consumes a round every two ticks.
    constexpr auto AK = *black::ResourceKey::Encode("BG1_AK1");
    constexpr auto Heavy = *black::ResourceKey::Encode("BG1_HVY");
    static_assert(black::FirstPersonFile::ShotStride(*black::ResourceKey::Encode("BG1_SNR")) == 0);
    for (unsigned shot = 0; shot < 45; ++shot)
    {
        const auto rounds = static_cast<std::uint16_t>(59u - shot);
        const float first = static_cast<float>(shot % 20) * 6.f;
        delta = Step;
        cycle.Advance(3, AK, rounds, .071f / 1.33f, 1.33f, clip, delta);
        if (clip.Cursor != first || std::abs(delta * 60.f - 2.f) > .001f)
            return 19;
        clip.Cursor += delta * 60.f;
        for (unsigned step = 0; step < 3; ++step)
        {
            delta = Step;
            cycle.Advance(3, AK, rounds, .071f / 1.33f, 1.33f, clip, delta);
            clip.Cursor += delta * 60.f;
            if (clip.Cursor > first + 6.f || clip.Cursor <= first + 2.f)
                return 20;
        }
    }
    clip.Frames = 162.f;
    delta = 1.f / 15.f;
    cycle.Advance(4, Heavy, 100, .1f / 1.33f, 1.33f, clip, delta);
    if (clip.Cursor != 0.f || std::abs(delta * 60.f - 4.f) > .001f)
        return 21;
    delta = 1.f / 120.f;
    cycle.Advance(4, Heavy, 99, .1f / 1.33f, 1.33f, clip, delta);
    if (clip.Cursor != 8.f || !(delta > 0.f && delta * 60.f < 1.f))
        return 22;
    return 0;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
