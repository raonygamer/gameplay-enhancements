#include <gameplay/NWave.hpp>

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
    /// The rendered wave's amplitude.
    constexpr float Amplitude = 0.5f;
    /// Its front shock's height in 16-bit samples.
    constexpr double Height = Amplitude * 32767.0;
}

/// @return The number of failed checks.
int main()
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

    const gameplay::NWave rendered = { 1000.f, static_cast<float>(Between) / Rate };
    std::array<std::int16_t, 256> samples = {};
    samples.fill(1);
    const std::size_t count = rendered.Render(samples, Rate, Amplitude);
    Check(count == Between + 2 * gameplay::NWave::Spread + 1, "the wave takes its duration and a spread on either side");
    Check(std::all_of(samples.begin() + static_cast<std::ptrdiff_t>(count), samples.end(), [](std::int16_t sample)
    {
        return sample == 0;
    }),
          "silence follows the wave");
    const auto at = [&](std::size_t sample)
    {
        return samples[gameplay::NWave::Spread + sample] / Height;
    };
    Check(std::abs(samples[0] / Height) < 0.01, "silence leads the front shock");
    Check(std::abs(at(4) - 0.5) < 0.03, "the pressure falls from the front shock");
    Check(std::abs(at(Between / 2)) < 0.03, "the pressure crosses the air's halfway between the shocks");
    Check(std::abs(at(12) + 0.5) < 0.03, "the pressure falls under the air's toward the rear shock");
    long long sum = 0;
    int largest = 0;
    for (std::size_t sample = 0; sample < count; ++sample)
    {
        sum += samples[sample];
        largest = std::max(largest, std::abs(static_cast<int>(samples[sample])));
    }
    Check(std::abs(static_cast<double>(sum)) < 0.05 * Height, "the wave carries no constant pressure");
    Check(largest < 1.1 * Height, "the shocks barely overshoot");

    std::array<std::int16_t, 10> clipped = {};
    Check(rendered.Render(clipped, Rate, Amplitude) == clipped.size(), "a span too short takes what fits");
    std::array<std::int16_t, 8> quiet = {};
    quiet.fill(1);
    Check(gameplay::NWave{}.Render(quiet, Rate, Amplitude) == 0 && std::all_of(quiet.begin(), quiet.end(), [](std::int16_t sample)
    {
        return sample == 0;
    }),
          "no wave renders silence");
    return failures;
}
