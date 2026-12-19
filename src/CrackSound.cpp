#include <gameplay/CrackSound.hpp>

#include <algorithm>
#include <cmath>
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

    void CrackSound::Render(std::span<std::int16_t> samples, float rate, float amplitude) const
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
