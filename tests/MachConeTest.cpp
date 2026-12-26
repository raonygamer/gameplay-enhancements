#include <gameplay/MachCone.hpp>
#include <runner/tests/Suite.hpp>

#include <cmath>
#include <cstdio>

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

    /// The speed of sound the checks use, in m/s.
    constexpr float SoundSpeed = 343.f;
    /// A bullet at Mach 2.
    constexpr float Speed = 2.f * SoundSpeed;
}

/// @return The number of failed checks.
static int Run()
{
    const black::Vector3 origin = { 0.f, 0.f, 0.f };
    const black::Vector3 forward = { 1.f, 0.f, 0.f };
    const black::Vector3 beside = { 100.f, 10.f, 0.f };

    // At Mach 2 the cone's half angle is 30°: the crack comes from r / tan 60° short of the nearest point, and
    // reaches the listener when the bullet is r tan 60° past it.
    const std::optional<gameplay::MachCone> cone = gameplay::MachCone::Find(origin, forward, 1000.f, Speed, beside, SoundSpeed);
    Check(cone.has_value(), "a listener beside a supersonic path hears a crack");
    if (cone)
    {
        const float slope = std::sqrt(3.f);
        Check(Near(cone->Miss, 10.f, 1e-4f) && Near(cone->Mach, 2.f, 1e-6f), "the miss distance and the Mach number");
        Check(Near(cone->Source[0], 100.f - 10.f / slope, 1e-3f) && cone->Source[1] == 0.f && cone->Source[2] == 0.f, "the crack comes from the path, short of the nearest point");
        Check(Near(cone->Arrival, (100.f + 10.f * slope) / Speed, 1e-5f), "the crack arrives as the cone sweeps the listener");
        const float travelled = std::hypot(beside[0] - cone->Source[0], beside[1] - cone->Source[1]);
        Check(Near(cone->Arrival, cone->Source[0] / Speed + travelled / SoundSpeed, 1e-5f), "the crack travels from its source at the speed of sound");
    }

    const black::Vector3 tilted = { 0.6f, 0.8f, 0.f };
    const black::Vector3 start = { 1.f, 2.f, 3.f };
    const black::Vector3 aside = { 1.f + 60.f - 8.f, 2.f + 80.f + 6.f, 3.f };
    const std::optional<gameplay::MachCone> turned = gameplay::MachCone::Find(start, tilted, 1000.f, Speed, aside, SoundSpeed);
    Check(turned && cone && Near(turned->Arrival, cone->Arrival, 1e-5f) && Near(turned->Miss, 10.f, 1e-3f), "a path in another direction from another muzzle hears the same");

    Check(!gameplay::MachCone::Find(origin, forward, 1000.f, 300.f, beside, SoundSpeed), "a subsonic bullet makes no crack");
    Check(!gameplay::MachCone::Find(origin, forward, 1000.f, SoundSpeed, beside, SoundSpeed), "a bullet at the speed of sound makes no crack");
    Check(!gameplay::MachCone::Find(origin, forward, 1000.f, Speed, { 100.f, 0.01f, 0.f }, SoundSpeed), "a listener on the path hears no crack");
    Check(!gameplay::MachCone::Find(origin, forward, 1000.f, Speed, { -50.f, 10.f, 0.f }, SoundSpeed), "a listener behind the muzzle hears no crack");
    Check(!gameplay::MachCone::Find(origin, forward, 1000.f, Speed, { 2.f, 10.f, 0.f }, SoundSpeed), "a listener the cone reaches only from behind the muzzle hears no crack");
    Check(!gameplay::MachCone::Find(origin, forward, 50.f, Speed, beside, SoundSpeed), "a bullet that stopped short of the crack's source makes none");
    Check(!gameplay::MachCone::Find(origin, forward, 0.f, Speed, beside, SoundSpeed), "a path of no length makes no crack");
    return failures;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
