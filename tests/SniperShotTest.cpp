#include <gameplay/SniperShot.hpp>
#include <runner/tests/Suite.hpp>

#include <cmath>
#include <cstdio>
#include <numbers>

namespace
{
    int failures = 0;

    /// @param passed Whether the check held.
    /// @param what What was checked.
    void Check(bool passed, const char* what)
    {
        if (!passed)
        {
            std::fprintf(stderr, "FAIL: %s\n", what);
            ++failures;
        }
    }

    /// @param value A value.
    /// @param expected What it should be.
    /// @param tolerance How far it may be from it.
    /// @return Whether it is within the tolerance.
    bool Near(float value, float expected, float tolerance)
    {
        return std::abs(value - expected) <= tolerance;
    }

    /// @return The angle between a and b, in radians.
    float Angle(const black::Vector3& a, const black::Vector3& b)
    {
        const float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        return std::acos(dot / (std::hypot(a[0], a[1], a[2]) * std::hypot(b[0], b[1], b[2])));
    }

    /// @return The least distance between [start, end] and the body's axis, from feet up BodyHeight, sampled.
    float PassesAt(const black::Vector3& start, const black::Vector3& end, const black::Vector3& feet)
    {
        float nearest = 1e9f;
        constexpr int Steps = 4096;
        for (int step = 0; step <= Steps; ++step)
        {
            const float share = static_cast<float>(step) / Steps;
            const float x = start[0] + (end[0] - start[0]) * share - feet[0];
            const float y = start[1] + (end[1] - start[1]) * share - feet[1];
            const float z = start[2] + (end[2] - start[2]) * share - feet[2];
            const float above = std::fmax(-y, std::fmax(y - gameplay::SniperShot::BodyHeight, 0.f));
            nearest = std::fmin(nearest, std::hypot(x, above, z));
        }
        return nearest;
    }

    /// Half a 60° vertical field of view.
    constexpr float HalfAngle = std::numbers::pi_v<float> / 6.f;
    /// How far a mark may stray from the ground's height.
    constexpr float Flat = 1e-5f;
}

/// @return The number of failed checks.
static int Run()
{
    using gameplay::SniperShot;
    constexpr black::Vector4 Shooter = { 10.f, 2.f, -7.f, 1.f };
    constexpr black::Vector4 NearAim = { 19.f, 3.5f, -7.f, 0.f };
    constexpr black::Vector4 FarAim = { 10.f, 3.5f, 87.f, 1.f };
    Check(SniperShot::FlightStep(Shooter, NearAim, 940.f, 1.f / 30.f) == .5f, "9 m takes one update at 30 Hz");
    Check(Near(SniperShot::FlightStep(Shooter, FarAim, 940.f, .02f), .1f, .00001f), "94 m takes five updates at 50 Hz");
    Check(Near(SniperShot::FlightStep(Shooter, FarAim, 470.f, .02f), .05f, .00001f), "the configured round speed controls flight");
    Check(SniperShot::FlightStep(Shooter, NearAim, 940.f, 0.f) == 0.f, "pause stops the sniper clock");
    Check(SniperShot::FlightStep(Shooter, { 10.f, 3.5f, -7.f, 0.f }, 940.f, .01f) == .5f, "zero distance completes without division");

    const black::Vector3 feet = { 0.f, 0.f, 0.f };
    const float rise = 60.f * std::sin(SniperShot::LethalElevation);

    Check(SniperShot::IsLethal({ 0.f, 2.f, 60.f }, feet), "a hit from 60 m and 2 m up kills");
    Check(!SniperShot::IsLethal({ 0.f, 0.f, 60.f }, feet), "a hit from 60 m on level ground does not");
    Check(!SniperShot::IsLethal({ 0.f, 5.f, 40.f }, feet), "a hit from under 50 m does not");
    Check(!SniperShot::IsLethal({ 0.f, -5.f, 60.f }, feet), "a hit from below does not");
    Check(SniperShot::IsLethal({ 0.f, rise * 1.01f, std::sqrt(3600.f - rise * rise) }, feet), "a hit just over 1° up from 60 m kills");
    Check(!SniperShot::IsLethal({ 0.f, rise * 0.99f, std::sqrt(3600.f - rise * rise) }, feet), "a hit just under 1° up from 60 m does not");
    Check(SniperShot::IsLethal({ 30.f, 3.f, 45.f }, { 1.f, 1.f, 2.f }), "the distance is the feet's, in any direction");

    const SniperShot::View level = { { 0.f, 1.7f, 0.f }, { 0.f, 0.f, 1.f }, HalfAngle };
    constexpr float Stray = 0.005f;

    // A sniper in front of the player: the straight shot into the ground ahead stops short of the player.
    {
        const black::Vector3 muzzle = { 0.f, 11.5f, 100.f };
        const black::Vector3 mark = SniperShot::FindMiss(muzzle, feet, level, Stray);
        Check(Near(mark[0], 0.f, 1e-4f) && Near(mark[1], 0.f, Flat) && Near(mark[2], 20.f, 1e-4f), "a sniper ahead aims straight ahead, at the mark nearest the view's centre");
    }

    // A sniper behind the player: the straight shot would pass through the player, so it strikes aside.
    {
        const black::Vector3 muzzle = { 0.f, 11.5f, -100.f };
        const black::Vector3 mark = SniperShot::FindMiss(muzzle, feet, level, Stray);
        const float reach = std::hypot(mark[0], mark[2]);
        Check(Near(mark[1], 0.f, Flat) && reach >= 5.f - 1e-3f && reach <= 20.f + 1e-3f, "the mark lies on the ground, 5 to 20 m away");
        Check(mark[2] > 0.f && std::abs(mark[0]) > 1.f, "a sniper behind strikes ahead and aside");
        Check(Angle(level.Forward, { mark[0] - level.Eye[0], mark[1] - level.Eye[1], mark[2] - level.Eye[2] }) <= SniperShot::ViewShare * HalfAngle + 1e-4f, "the mark is in view");
        const float clearance = SniperShot::BodyRadius + SniperShot::Margin + Stray * std::hypot(muzzle[0], muzzle[1], muzzle[2]);
        Check(PassesAt(muzzle, mark, feet) >= clearance - 1e-2f, "its path keeps clear of the player");
    }

    // A view straight up sees no mark: the clear one nearest the view's centre, ahead towards the sniper.
    {
        const SniperShot::View up = { { 0.f, 1.7f, 0.f }, { 0.f, 1.f, 0.f }, HalfAngle };
        const black::Vector3 muzzle = { 0.f, 11.5f, 100.f };
        const black::Vector3 mark = SniperShot::FindMiss(muzzle, feet, up, Stray);
        Check(Near(mark[1], 0.f, Flat) && mark[2] > 0.f, "a view straight up takes its bearings towards the sniper");
    }

    // No view: every mark counts as seen, taking the bearings it is given.
    {
        const SniperShot::View none = { { 0.f, 1.7f, 0.f }, { 1.f, 0.f, 0.f }, std::numbers::pi_v<float> };
        const black::Vector3 muzzle = { 100.f, 11.5f, 0.f };
        const black::Vector3 mark = SniperShot::FindMiss(muzzle, feet, none, Stray);
        Check(Near(mark[0], 20.f, 1e-4f) && Near(mark[2], 0.f, 1e-4f), "without a view the shot strikes towards the sniper");
    }

    // A shot that may stray anywhere keeps clear of nothing: the mark whose path passes farthest.
    {
        const black::Vector3 muzzle = { 0.f, 11.5f, -100.f };
        const black::Vector3 mark = SniperShot::FindMiss(muzzle, feet, level, 1.f);
        const float reach = std::hypot(mark[0], mark[2]);
        Check(Near(mark[1], 0.f, Flat) && reach >= 5.f - 1e-3f && reach <= 20.f + 1e-3f, "with no clear mark it still strikes the ground nearby");
        Check(std::abs(mark[0]) > 1.f, "with no clear mark it strikes as far aside as it can");
    }

    std::fprintf(stderr, "%d failed\n", failures);
    return failures;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
