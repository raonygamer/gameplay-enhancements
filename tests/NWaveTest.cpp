#include <gameplay/NWave.hpp>
#include <runner/tests/Suite.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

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
    /// @param expected What it should be, not zero.
    /// @param tolerance Its largest relative error.
    /// @return Whether it is within the tolerance.
    bool Within(double value, double expected, double tolerance)
    {
        return std::abs(value / expected - 1.0) <= tolerance;
    }

    /// The sample rate the checks render at, a power of two so that the duration is exact.
    constexpr float Rate = 32768.f;
    /// The samples between the rendered wave's shocks.
    constexpr std::size_t Between = 16;
    /// The rendered wave's front shock's height.
    constexpr float Height = 0.5f;
}

/// @return The number of failed checks.
static int Run()
{
    // A 7.62 mm bullet 25.4 mm long at Mach 2, 10 m from the listener: 209.1 Pa over 0.2386 ms, worked by hand.
    const gameplay::NWave wave = gameplay::NWave::Find(2.f, 10.f, 0.00762f, 0.0254f, 101325.f, 343.f);
    Check(Within(wave.Peak, 209.1, 0.002), "the peak overpressure");
    Check(Within(wave.Duration, 2.386e-4, 0.002), "the duration");
    const gameplay::NWave farther = gameplay::NWave::Find(2.f, 160.f, 0.00762f, 0.0254f, 101325.f, 343.f);
    Check(Within(farther.Peak, wave.Peak / 8.0, 1e-4), "the peak falls as the distance to the power 3/4");
    Check(Within(farther.Duration, wave.Duration * 2.0, 1e-4), "the duration grows as the distance's fourth root");
    const gameplay::NWave subsonic = gameplay::NWave::Find(0.9f, 10.f, 0.00762f, 0.0254f, 101325.f, 343.f);
    Check(subsonic.Peak == 0.f && subsonic.Duration == 0.f, "a subsonic bullet makes no wave");
    const gameplay::NWave unsized = gameplay::NWave::Find(2.f, 10.f, 0.f, 0.0254f, 101325.f, 343.f);
    Check(unsized.Peak == 0.f && unsized.Duration == 0.f, "a bullet of no calibre makes no wave");

    constexpr std::size_t Spread = gameplay::NWave::Spread;
    const gameplay::NWave rendered = { 1000.f, static_cast<float>(Between) / Rate };
    std::array<float, 256> samples = {};
    rendered.Add(samples, Rate, static_cast<double>(Spread), Height);
    const std::size_t count = Between + 2 * Spread + 1;
    Check(std::all_of(samples.begin() + static_cast<std::ptrdiff_t>(count), samples.end(), [](float sample)
    {
        return sample == 0.f;
    }),
          "the wave takes its duration and a spread on either side");
    const auto at = [&](std::size_t sample)
    {
        return samples[Spread + sample] / Height;
    };
    Check(std::abs(samples[0] / Height) < 0.01f, "silence leads the front shock");
    Check(std::abs(at(4) - 0.5f) < 0.03f, "the pressure falls from the front shock");
    Check(std::abs(at(Between / 2)) < 0.03f, "the pressure crosses the air's halfway between the shocks");
    Check(std::abs(at(12) + 0.5f) < 0.03f, "the pressure falls under the air's toward the rear shock");
    double sum = 0.0;
    float largest = 0.f;
    for (std::size_t sample = 0; sample < count; ++sample)
    {
        sum += samples[sample];
        largest = std::max(largest, std::abs(samples[sample]));
    }
    Check(std::abs(sum) < 0.05 * Height, "the wave carries no constant pressure");
    Check(largest < 1.1f * Height, "the shocks barely overshoot");

    std::array<float, 256> twice = samples;
    rendered.Add(twice, Rate, static_cast<double>(Spread), Height);
    Check(std::abs(twice[Spread + 4] - 2.f * samples[Spread + 4]) < 1e-6f, "waves add");
    std::array<float, 10> clipped = {};
    rendered.Add(clipped, Rate, 2.0, Height);
    Check(std::abs(clipped[6] / Height - 0.5f) < 0.03f, "a span too short takes what fits");
    std::array<float, 10> beyond = {};
    rendered.Add(beyond, Rate, 1000.0, Height);
    Check(std::all_of(beyond.begin(), beyond.end(), [](float sample)
    {
        return sample == 0.f;
    }),
          "a wave past the span adds nothing");
    std::array<float, 8> quiet = {};
    quiet.fill(1.f);
    gameplay::NWave{}.Add(quiet, Rate, 0.0, Height);
    Check(std::all_of(quiet.begin(), quiet.end(), [](float sample)
    {
        return sample == 1.f;
    }),
          "no wave adds nothing");
    return failures;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
