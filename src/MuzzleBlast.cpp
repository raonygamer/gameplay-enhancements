#include <gameplay/MuzzleBlast.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace gameplay
{
    namespace
    {
        /// Angular increment per hertz at the output rate.
        constexpr float Radians = 2.f * std::numbers::pi_v<float> / MuzzleBlast::Rate;

        /// @param seconds Time for an envelope to fall to 1/e.
        /// @return Envelope multiplier per sample.
        float Decay(float seconds) noexcept
        {
            return std::exp(-1.f / (seconds * MuzzleBlast::Rate));
        }

        /// @param state Local generator state.
        /// @return One sample of zero-centred excitation.
        float Noise(std::uint32_t& state) noexcept
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return static_cast<float>(static_cast<std::int32_t>(state)) * 0x1p-31f;
        }

        /// Second-order bandpass with unit RMS for uniform excitation in [-1, 1].
        class Band
        {
        public:
            /// @param frequency Centre frequency in hertz.
            /// @param quality Ratio of centre frequency to bandwidth.
            Band(float frequency, float quality) noexcept
            {
                const float angle = frequency * Radians;
                const float alpha = std::sin(angle) / (2.f * quality);
                feedback = 2.f * std::cos(angle) / (1.f + alpha);
                damping = (1.f - alpha) / (1.f + alpha);
                gain = std::sqrt(3.f * alpha / (1.f + alpha));
            }

            /// @param difference Current noise sample minus the one two samples earlier.
            /// @return Filtered excitation.
            float Run(float difference) noexcept
            {
                const float value = gain * difference + feedback * last - damping * older;
                older = last;
                last = value;
                return value;
            }

        private:
            float feedback;  ///< First feedback coefficient.
            float damping;   ///< Second feedback coefficient.
            float gain;      ///< Drive adjusted for bandwidth.
            float last = 0;  ///< Most recent output.
            float older = 0; ///< Output two samples ago.
        };

        /// One pressure excursion and its recovery, with approximately zero net area.
        struct Pulse
        {
            float Height;  ///< Signed initial amplitude.
            float Step;    ///< Increment in units of the decay time.
            float Loss;    ///< Per-sample amplitude multiplier.
            float Age = 0; ///< Elapsed decay times.

            /// @param amplitude Initial height.
            /// @param seconds Decay time.
            Pulse(float amplitude, float seconds) noexcept :
                Height(amplitude),
                Step(1.f / (seconds * MuzzleBlast::Rate)),
                Loss(Decay(seconds))
            {
            }

            /// @return Next sample of the pulse.
            float Run() noexcept
            {
                // End the inaudible tail before the recurrence reaches denormals.
                if (Age > 24.f)
                {
                    return 0.f;
                }
                const float value = Height * (1.f - Age);
                Height *= Loss;
                Age += Step;
                return value;
            }
        };
    }

    bool MuzzleBlast::Render(std::span<std::int16_t, Samples> out, const ProjectileTable::Projectile& projectile, std::uint32_t seed) noexcept
    {
        if (!projectile.Blast || !(projectile.Blast->BarrelLength > 0.f && projectile.Blast->PressureScale > 0.f && projectile.Speed > 0.f && projectile.Diameter > 0.f && projectile.Length > 0.f))
        {
            std::ranges::fill(out, 0);
            return false;
        }

        // Sound design controls, bounded for custom profiles. The barrel sets the envelope timing
        // while the round controls the balance between the sharp front and the low body.
        seed = (seed + 1u) * 0x9e3779b9u;
        if (!seed)
        {
            seed = 1;
        }
        const float variation = 1.f + 0.035f * Noise(seed);
        const float span = std::clamp(projectile.Blast->BarrelLength, 0.09f, 0.8f);
        const float pressure = std::min(2.f, projectile.Blast->PressureScale);
        const float fast = std::clamp((projectile.Speed - 330.f) / 620.f, 0.f, 1.f);
        const float width = std::clamp((projectile.Diameter - 0.005f) / 0.004f, 0.f, 1.f);
        const float buck = projectile.Round == "00_buck" ? 1.f : 0.f;
        const float weight = std::clamp((projectile.Length - 0.012f) / 0.024f, 0.f, 1.f);
        const float body = (0.40f + 0.7f * span + 0.54f * weight + 0.84f * buck) * variation;
        const float colour = variation * (1.01f + 0.34f * fast - 0.52f * width * fast - 0.48f * buck);
        Band edge(4700.f * colour, 0.5f);
        Band gas(1420.f * colour, 0.52f);
        Band bodyNoise(312.f / body, 0.62f);
        Band bass(94.f / std::sqrt(body), 0.8f);
        Pulse attack(1.6f, 0.00032f * body);
        Pulse push(1.12f, 0.0016f * body);
        Pulse recovery(-0.66f, 0.0025f * body);
        const float scaledRate = body * Rate;
        const auto pushAt = static_cast<std::size_t>(scaledRate * 0.00032f);
        const auto recoverAt = static_cast<std::size_t>(scaledRate * 0.00093f);
        // Short irregular surges interrupt the decay instead of repeating a pitched impulse.
        std::array<std::size_t, 6> surges{};
        for (std::size_t j = 0; j < surges.size(); ++j)
        {
            surges[j] = static_cast<std::size_t>(scaledRate * (0.0045f + 0.0049f * static_cast<float>(j) + 0.0024f * Noise(seed)));
        }
        std::size_t next = 0;
        const float edgeLoss = Decay(0.0034f * body);
        const float gasLoss = Decay(0.0065f * body);
        const float midLoss = Decay(0.012f * body);
        const float bassLoss = Decay(0.019f * body);
        const float rise = 1.f / (0.015f * scaledRate);
        const float rumble = 1.f / (0.023f * scaledRate);
        const float dcRate = 1.f - std::exp(-Radians * 42.f);
        float sharp = 0.72f * colour;
        float rush = 0.42f;
        float mid = 0.25f;
        float deep = 0.37f;
        float last = 0.f;
        float older = 0.f;
        float dc = 0.f;
        constexpr std::size_t Fade = Rate / 100;
        for (std::size_t i = 0; i < Samples; ++i)
        {
            if (next < surges.size() && i == surges[next])
            {
                sharp += (0.42f + 0.25f * Noise(seed)) * (1.f - 0.1f * static_cast<float>(next));
                ++next;
            }
            const float random = Noise(seed);
            const float difference = random - older;
            older = last;
            last = random;
            const float t = static_cast<float>(i);
            const float air = std::max(0.f, 1.f - std::abs(t * rise - 1.f));
            const float low = std::max(0.f, 1.f - std::abs(t * rumble - 1.f));
            float raw = attack.Run();
            if (i >= pushAt)
            {
                raw += push.Run();
            }
            if (i >= recoverAt)
            {
                raw += recovery.Run();
            }
            raw += edge.Run(difference) * (sharp + 0.19f * colour * air) + gas.Run(difference) * (rush + 0.21f * air);
            raw += bodyNoise.Run(difference) * mid + bass.Run(difference) * (deep + (0.17f + 0.18f * weight + 0.22f * buck) * low);
            // Saturate the combined source, then remove bias before the final fade.
            const float sample = raw * pressure * 2.25f;
            const float limited = sample / std::sqrt(1.f + sample * sample);
            dc += dcRate * (limited - dc);
            const float fade = std::min(1.f, static_cast<float>(Samples - 1 - i) / Fade);
            out[i] = static_cast<std::int16_t>(std::clamp((limited - dc) * fade * 19500.f, -32767.f, 32767.f));
            sharp *= edgeLoss;
            rush *= gasLoss;
            mid *= midLoss;
            deep *= bassLoss;
        }
        return true;
    }
}
