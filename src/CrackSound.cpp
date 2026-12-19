#include <gameplay/CrackSound.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>
#include <vector>

namespace gameplay
{
    namespace
    {
        /// The largest 16-bit sample.
        constexpr float FullScale = 32767.f;

        /// @param wave A wave as heard.
        /// @return It as played: lengthened to MinDuration if shorter, at the peak that keeps its exposure.
        NWave Play(const NWave& wave) noexcept
        {
            if (!(wave.Peak > 0.f) || !(wave.Duration > 0.f) || wave.Duration >= CrackSound::MinDuration)
            {
                return wave;
            }
            return { wave.Peak * std::sqrt(wave.Duration / CrackSound::MinDuration), CrackSound::MinDuration };
        }

        /// Adds a crack's tail: echoes of its direct wave, from that wave's end to the last sample.
        ///
        /// @param samples Where to add it, the direct wave's front shock NWave::Spread samples in, at a height of 1.
        /// @param direct The direct wave as played.
        /// @param rate The samples a second.
        /// @param seed What the echoes are drawn from.
        void AddTail(std::span<float> samples, const NWave& direct, float rate, std::uint32_t seed)
        {
            // Every echo is the same wave, so it is rendered once and added at whole samples.
            thread_local std::vector<float> echo;
            const auto between = static_cast<std::size_t>(direct.Duration * rate);
            echo.assign(between + 2 * NWave::Spread + 1, 0.f);
            direct.Add(echo, rate, static_cast<double>(NWave::Spread), 1.f);
            if (samples.size() <= between + echo.size())
            {
                return;
            }
            const std::size_t room = samples.size() - between - echo.size();
            std::minstd_rand random(seed);
            std::uniform_int_distribution<std::size_t> place(0, room);
            std::uniform_real_distribution<float> strength(-CrackSound::TailLevel, CrackSound::TailLevel);
            const auto count = static_cast<std::size_t>(static_cast<float>(room) / rate * CrackSound::TailDensity);
            const auto fade = CrackSound::TailFade * rate;
            for (std::size_t drawn = 0; drawn < count; ++drawn)
            {
                const std::size_t after = place(random);
                const float fading = std::min(1.f, static_cast<float>(room - after) / fade);
                const float height = strength(random) * fading * std::exp(-static_cast<float>(after) / (rate * CrackSound::TailDecay));
                const std::span<float> at = samples.subspan(between + after, echo.size());
                std::ranges::transform(at, echo, at.begin(), [height](float sample, float wave)
                {
                    return sample + wave * height;
                });
            }
        }
    }

    float CrackSound::GetGain() const noexcept
    {
        const NWave played = Play(Direct);
        if (!(played.Peak > 0.f) || !(played.Duration > 0.f))
        {
            return 0.f;
        }
        // The peak of an N wave MinDuration long whose exposure is FullExposure.
        const float full = std::sqrt(3.f * FullExposure / MinDuration);
        return std::min(1.f, played.Peak / full);
    }

    void CrackSound::Render(std::span<std::int16_t> samples, float rate, float amplitude, std::uint32_t seed) const
    {
        thread_local std::vector<float> mixed;
        mixed.assign(samples.size(), 0.f);
        const NWave direct = Play(Direct);
        if (direct.Peak > 0.f && direct.Duration > 0.f)
        {
            const auto start = static_cast<double>(NWave::Spread);
            direct.Add(mixed, rate, start, 1.f);
            const NWave reflected = Play(Reflected);
            if (reflected.Peak > 0.f && Delay >= 0.f)
            {
                reflected.Add(mixed, rate, start + static_cast<double>(Delay) * rate, GroundReflection * reflected.Peak / direct.Peak);
            }
            AddTail(mixed, direct, rate, seed);
        }
        float largest = 0.f;
        for (const float value : mixed)
        {
            largest = std::max(largest, std::abs(value));
        }
        float scale = std::clamp(amplitude, 0.f, 1.f);
        if (largest * scale > 1.f)
        {
            scale = 1.f / largest;
        }
        scale *= FullScale;
        std::ranges::transform(mixed, samples.begin(), [scale](float value)
        {
            return static_cast<std::int16_t>(std::clamp(std::round(value * scale), -FullScale - 1.f, FullScale));
        });
    }
}
