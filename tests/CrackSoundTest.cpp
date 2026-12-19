#include <gameplay/CrackSound.hpp>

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
    /// @param expected What it should be.
    /// @param tolerance How far it may be from it.
    /// @return Whether it is within the tolerance.
    bool Near(float value, float expected, float tolerance)
    {
        return std::abs(value - expected) <= tolerance;
    }

    /// The sample rate the checks render at, at which MinDuration is 32 samples.
    constexpr float Rate = 32000.f;
    /// The rendered direct wave's front shock's height, as a fraction of full scale.
    constexpr float Amplitude = 0.5f;
    /// That height in 16-bit samples.
    constexpr float Height = Amplitude * 32767.f;
}

/// @return The number of failed checks.
int main()
{
    using gameplay::CrackSound;
    using gameplay::NWave;

    // An exposure of FullExposure, Peak² × Duration / 3, plays at full gain however short its wave.
    const float fullPeak = std::sqrt(3.f * CrackSound::FullExposure / 0.00025f);
    Check(Near(CrackSound{ { fullPeak, 0.00025f }, {}, 0.f }.GetGain(), 1.f, 1e-3f), "FullExposure plays at full gain");
    Check(Near(CrackSound{ { fullPeak * std::sqrt(2.f), 0.000125f }, {}, 0.f }.GetGain(), 1.f, 1e-3f), "the same exposure in half the time plays alike");
    Check(Near(CrackSound{ { fullPeak / 2.f, 0.00025f }, {}, 0.f }.GetGain(), 0.5f, 1e-3f), "a quarter of the exposure plays at half the gain");
    Check(CrackSound{ { fullPeak * 4.f, 0.00025f }, {}, 0.f }.GetGain() == 1.f, "a louder crack plays at full gain");
    Check(CrackSound{}.GetGain() == 0.f, "no wave plays at no gain");

    // A wave longer than MinDuration plays its own length, at a gain whose square over that length keeps its exposure.
    const CrackSound longer = { { 100.f, 0.002f }, {}, 0.f };
    const float exposure = 100.f * 100.f * 0.002f / 3.f;
    const float gain = longer.GetGain();
    Check(Near(gain * gain * 0.002f, exposure / CrackSound::FullExposure * CrackSound::MinDuration, 1e-6f), "a long wave keeps its exposure");

    // A 0.2 ms wave plays 1 ms long, 32 samples; its reflection, half as strong, 3 ms (96 samples) later.
    constexpr std::size_t Spread = NWave::Spread;
    constexpr std::size_t Between = 32;
    constexpr std::size_t Late = 96;
    const CrackSound sound = { { 200.f, 0.0002f }, { 100.f, 0.0002f }, static_cast<float>(Late) / Rate };
    std::array<std::int16_t, 256> samples = {};
    samples.fill(1);
    sound.Render(samples, Rate, Amplitude, 1);
    const auto at = [&](std::size_t sample)
    {
        return samples[Spread + sample] / Height;
    };
    Check(std::abs(at(0) - 0.5f) < 0.03f, "the front shock lands Spread samples in");
    Check(std::abs(at(4) - 0.75f) < 0.03f, "the pressure falls from the front shock over MinDuration");
    Check(std::abs(at(Between / 2)) < 0.03f, "the pressure crosses the air's halfway through MinDuration");
    Check(std::abs(at(Between - 4) + 0.75f) < 0.03f, "the pressure falls under the air's toward the rear shock");
    // The same seed gives the same tail, so that the reflection is all that differs without it.
    const float reflected = CrackSound::GroundReflection * 0.5f;
    std::array<std::int16_t, 256> alone = {};
    CrackSound{ sound.Direct, {}, 0.f }.Render(alone, Rate, Amplitude, 1);
    Check(std::abs(at(Late + 4) - alone[Spread + Late + 4] / Height - 0.75f * reflected) < 0.03f, "the reflection follows Delay later, as much weaker as its peak");

    // A crack's 100 ms, 3200 samples: the tail falls by TailDecay, ends in silence and leaves the peak to the shock.
    std::array<std::int16_t, 3200> tailed = {};
    std::array<std::int16_t, 3200> again = {};
    std::array<std::int16_t, 3200> other = {};
    sound.Render(tailed, Rate, Amplitude, 7);
    sound.Render(again, Rate, Amplitude, 7);
    sound.Render(other, Rate, Amplitude, 8);
    Check(tailed == again, "a seed always gives the same tail");
    Check(tailed != other, "another seed gives another tail");
    const auto level = [&](std::size_t from, std::size_t to)
    {
        float power = 0.f;
        for (std::size_t sample = from; sample < to; ++sample)
        {
            const float value = tailed[sample] / Height;
            power += value * value;
        }
        return std::sqrt(power / static_cast<float>(to - from));
    };
    const float early = level(320, 960);
    Check(early > 0.05f && early < 0.5f, "the tail is heard under the shock");
    Check(level(1280, 1920) < early * 0.6f, "the tail falls");
    Check(level(1920, 2560) < level(1280, 1920), "the tail goes on falling");
    Check(std::abs(static_cast<int>(tailed.back())) < 0.01f * Height, "the tail ends in silence");

    // A reflection on top of the direct wave is scaled down rather than clipped.
    const CrackSound overlapping = { { 200.f, 0.0002f }, { 200.f, 0.0002f }, 0.f };
    std::array<std::int16_t, 128> loud = {};
    overlapping.Render(loud, Rate, 1.f, 1);
    const auto largest = std::ranges::max(loud, {}, [](std::int16_t sample)
    {
        return std::abs(static_cast<int>(sample));
    });
    const auto clipped = std::ranges::count_if(loud, [](std::int16_t sample)
    {
        return std::abs(static_cast<int>(sample)) >= 32767;
    });
    // Only the two extremes, the front shock's overshoot and the rear one's, reach full scale.
    Check(std::abs(static_cast<int>(largest)) > 32000 && clipped <= 2, "overlapping waves fit full scale");
    return failures;
}
