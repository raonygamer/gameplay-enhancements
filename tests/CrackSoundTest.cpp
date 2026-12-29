#include <gameplay/CrackSound.hpp>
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
    /// @param expected What it should be.
    /// @param tolerance How far it may be from it.
    /// @return Whether it is within the tolerance.
    bool Near(float value, float expected, float tolerance)
    {
        return std::abs(value - expected) <= tolerance;
    }

    /// The sample rate the checks render at, at which ReferenceDuration is 32 samples.
    constexpr float Rate = 32000.f;
    /// The rendered direct wave's front shock's height, as a fraction of full scale.
    constexpr float Amplitude = 0.25f;
    /// The peak pressure in 16-bit samples.
    constexpr float Height = Amplitude * 32767.f;
}

/// @return The number of failed checks.
static int Run()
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

    // A wave longer than ReferenceDuration plays its own length, at a gain whose square over that length keeps its exposure.
    const CrackSound longer = { { 100.f, 0.002f }, {}, 0.f };
    const float exposure = 100.f * 100.f * 0.002f / 3.f;
    const float gain = longer.GetGain();
    Check(Near(gain * gain * 0.002f, exposure / CrackSound::FullExposure * CrackSound::ReferenceDuration, 1e-6f), "a long wave keeps its exposure");

    // A quarter millisecond separates the shocks by eight samples. Give the ground
    // reflection a different duration so a shared length would fail this check.
    constexpr std::size_t Late = 96;
    const CrackSound sound = { { 200.f, 0.00025f }, { 100.f, 0.000375f }, static_cast<float>(Late) / Rate };
    std::array<std::int16_t, 144> samples = {};
    std::array<float, 144> expected = {};
    sound.Direct.Add(expected, Rate, NWave::Spread, 1.f);
    sound.Reflected.Add(expected, Rate, NWave::Spread + Late, CrackSound::GroundReflection * 0.5f);
    sound.Render(samples, Rate, Amplitude, 1);
    std::array<std::int16_t, 144> alone = {};
    CrackSound{ sound.Direct, {}, 0.f }.Render(alone, Rate, Amplitude, 1);
    std::array<std::int16_t, 32> pulse = {};
    sound.Render(pulse, Rate, Amplitude, 1);
    for (std::size_t i = 0; i < 8; ++i)
    {
        const auto at = NWave::Spread + i;
        Check(Near(pulse[at] / Height, expected[at], 0.002f), "the direct wave keeps its calculated duration and energy");
    }
    for (std::size_t i = Late; i < samples.size(); ++i)
    {
        Check(Near((samples[i] - alone[i]) / Height, expected[i], 0.002f), "reflection keeps its own duration, delay and relative pressure");
    }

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

    // A simultaneous reflection passes through the peak limiter.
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
    // The limiter leaves a little headroom even on coincident peaks.
    Check(std::abs(static_cast<int>(largest)) > 30000 && clipped == 0, "overlapping waves fit full scale");
    const CrackSound close = { { 800.f, 0.00016f }, {}, 0.f };
    // The attack must survive soft limiting even at the highest volume. Average
    // several seeded passes so the test does not depend on one echo pattern.
    for (const float volume : { 100.f, 200.f })
    {
        double attack = 0., total = 0.;
        std::array<std::int16_t, 4800> samples48 = {};
        for (unsigned seed = 1; seed <= 8; ++seed)
        {
            close.Render(samples48, 48000.f, .9f * CrackSound::VolumeGain(volume), seed);
            for (std::size_t i = 0; i < samples48.size(); ++i)
            {
                const double sample = samples48[i];
                if (i < 480)
                    attack += sample * sample;
                total += sample * sample;
            }
        }
        Check(attack > total * (volume == 100.f ? .68 : .54), "most of the crack energy arrives in the first 10 ms");
    }
    const auto power = [&](float amplitude)
    {
        std::array<std::int16_t, 4800> wave = {};
        close.Render(wave, 48000.f, amplitude, 9);
        float energy = 0.f;
        for (const auto value : wave)
        {
            const float normalized = value / 32767.f;
            energy += normalized * normalized;
        }
        return energy / static_cast<float>(wave.size());
    };
    const float normal = power(0.9f);
    Check(normal > 0.005f && normal < 0.025f, "a short rifle crack stays near the reference playback level");
    Check(CrackSound::VolumeGain(50.f) == 1.f && CrackSound::VolumeGain(100.f) == 2.f, "the former maximum is now the default");
    const float standard = power(0.9f * CrackSound::VolumeGain(100.f));
    const float maximum = power(0.9f * CrackSound::VolumeGain(200.f));
    Check(standard > 2.f * normal, "boost is audible above channel unity");
    Check(maximum > 2.f * standard, "200 percent adds energy even after soft limiting");
    Check(power(CrackSound::VolumeGain(0.f)) == 0.f, "zero volume is silent");
    overlapping.Render(loud, Rate, 0.9f * CrackSound::VolumeGain(200.f), 1);
    Check(std::ranges::none_of(loud, [](std::int16_t sample)
    {
        return std::abs(static_cast<int>(sample)) >= 32767;
    }),
          "the loudest coincident shocks retain headroom at 200 percent");
    return failures;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
