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

        /// @param sample Signed sample relative to full scale.
        /// @return A linear response up to 75% and a smooth approach to full scale above it.
        float Limit(float sample) noexcept
        {
            const float magnitude = std::abs(sample);
            if (magnitude <= 0.75f)
            {
                return sample;
            }
            return std::copysign(1.f - 0.0625f / (magnitude - 0.5f), sample);
        }

        /// Adds a crack's tail: echoes of its direct wave, from that wave's end to the last sample.
        ///
        /// @param samples Where to add it, the direct wave's front shock NWave::Spread samples in, at a height of 1.
        /// @param direct The direct wave as played.
        /// @param rate The samples a second.
        /// @param seed What the echoes are drawn from.
        void AddTail(std::span<float> samples, const NWave& direct, float rate, std::uint32_t seed)
        {
            // Keep the transient clear. Scatter the same band-limited wave at
            // fractional delays so the tail does not repeat one sampled click.
            constexpr std::size_t Phases = 8;
            const auto between = static_cast<std::size_t>(std::ceil(direct.Duration * rate));
            const auto first = between + NWave::Spread;
            const auto width = between + 2 * NWave::Spread + 2;
            if (samples.size() <= first + width)
            {
                return;
            }
            thread_local std::vector<float> echoes;
            echoes.assign(width * Phases, 0.f);
            for (std::size_t phase = 0; phase < Phases; ++phase)
            {
                const double delay = static_cast<double>(phase) / Phases;
                direct.Add(std::span(echoes).subspan(width * phase, width), rate, NWave::Spread + delay, 1.f);
            }

            // Shorter waves carry proportionally less energy. Increase the
            // echo density instead of stretching the pulse or clipping its peaks.
            const float density = CrackSound::TailDensity * std::clamp(CrackSound::ReferenceDuration / direct.Duration, 1.f, 12.f);
            const std::size_t room = samples.size() - first - width;
            const auto count = static_cast<std::size_t>(static_cast<float>(room) / rate * density);
            std::minstd_rand random(seed);
            std::uniform_int_distribution<std::size_t> place(0, room * Phases - 1);
            std::uniform_real_distribution<float> strength(-CrackSound::TailLevel, CrackSound::TailLevel);
            const float fade = CrackSound::TailFade * rate;
            for (std::size_t drawn = 0; drawn < count; ++drawn)
            {
                const auto offset = place(random);
                const auto after = offset / Phases;
                const float fading = std::min(1.f, static_cast<float>(room - after) / fade);
                const float height = strength(random) * fading * std::exp(-static_cast<float>(after) / (rate * CrackSound::TailDecay));
                const auto at = samples.subspan(first + after, width);
                const auto echo = std::span(echoes).subspan(width * (offset % Phases), width);
                std::ranges::transform(at, echo, at.begin(), [height](float sample, float wave)
                {
                    return sample + wave * height;
                });
            }
        }
    }

    float CrackSound::GetGain() const noexcept
    {
        if (!(Direct.Peak > 0.f) || !(Direct.Duration > 0.f))
        {
            return 0.f;
        }
        const float duration = std::min(ReferenceDuration, Direct.Duration);
        return std::min(1.f, Direct.Peak * std::sqrt(duration / (3.f * FullExposure)));
    }

    void CrackSound::Render(std::span<std::int16_t> samples, float rate, float amplitude, std::uint32_t seed) const
    {
        if (!(Direct.Peak > 0.f && Direct.Duration > 0.f && rate > 0.f && amplitude > 0.f))
        {
            std::ranges::fill(samples, 0);
            return;
        }
        thread_local std::vector<float> mixed;
        mixed.assign(samples.size(), 0.f);
        const NWave& direct = Direct;
        const auto start = static_cast<double>(NWave::Spread);
        direct.Add(mixed, rate, start, 1.f);
        const NWave& reflected = Reflected;
        if (reflected.Peak > 0.f && Delay >= 0.f)
        {
            reflected.Add(mixed, rate, start + static_cast<double>(Delay) * rate, GroundReflection * reflected.Peak / direct.Peak);
        }
        AddTail(mixed, direct, rate, seed);
        std::ranges::transform(mixed, samples.begin(), [amplitude](float value)
        {
            return static_cast<std::int16_t>(std::round(Limit(value * amplitude) * FullScale));
        });
    }
}
