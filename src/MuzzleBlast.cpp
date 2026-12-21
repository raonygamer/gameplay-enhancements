#include <gameplay/MuzzleBlast.hpp>

#include <algorithm>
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

        /// A damped mode with a sine impulse response and zero initial displacement.
        class Mode
        {
        public:
            /// @param frequency Centre frequency in hertz.
            /// @param seconds Amplitude decay time.
            Mode(float frequency, float seconds) noexcept
            {
                const float radius = Decay(seconds);
                feedback = 2.f * radius * std::cos(Radians * frequency);
                previous = radius * radius;
                drive = std::sin(Radians * frequency);
            }

            /// @param excitation Incoming impulse and gas noise.
            /// @return Current mode amplitude.
            float Run(float excitation) noexcept
            {
                const float value = drive * excitation + feedback * last - previous * older;
                older = last;
                last = value;
                return value;
            }

        private:
            float feedback;  ///< Contribution of the previous output.
            float previous;  ///< Loss over two samples.
            float drive;     ///< Frequency compensation for the impulse.
            float last = 0;  ///< Most recent output.
            float older = 0; ///< Output two samples ago.
        };
    }

    bool MuzzleBlast::Render(std::span<std::int16_t, Samples> out, const ProjectileTable::Projectile& projectile, std::uint32_t seed) noexcept
    {
        if (!projectile.Blast || !(projectile.Blast->BarrelLength > 0.f && projectile.Blast->PressureScale > 0.f && projectile.Speed > 0.f && projectile.Diameter > 0.f && projectile.Length > 0.f))
        {
            std::ranges::fill(out, 0);
            return false;
        }

        // Sound design controls, bounded for custom profiles. The barrel sets the resonances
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
        const float body = (0.50f + 0.67f * span + 0.44f * weight + 0.65f * buck) * variation;
        const float colour = variation * (0.96f + 0.48f * fast - 0.36f * width - 0.16f * buck);
        Mode thump(95.f / body, 0.008f * body);
        Mode throat(161.f * colour / (span + 0.095f), 0.0024f * body);
        Mode edge(2130.f * colour, 0.00087f);

        const float pulseDecay = Decay(0.00033f * body);
        const float edgeDecay = Decay(0.0055f + 0.003f * fast);
        const float gasDecay = Decay(0.017f * body);
        const float cutoff = 1.f - std::exp(-Radians * (3950.f * colour));
        const float bite = 0.6f + 0.37f * fast - 0.26f * width;
        const float chest = 0.24f + 0.23f * width + 0.16f * weight;
        float pulse = 1.f;
        float bright = 1.f;
        float gas = 1.f;
        float wind = 0.f;
        float dc = 0.f;
        float bias = 0.f;
        const float dcRate = 1.f - std::exp(-Radians * 32.f);
        constexpr std::size_t Fade = Rate / 100;
        for (std::size_t i = 0; i < Samples; ++i)
        {
            const float noise = Noise(seed);
            wind += cutoff * (noise - wind);
            const float impulse = i == 0 ? 1.f : 0.f;
            const float low = thump.Run(impulse + 0.071f * noise * gas);
            const float mid = throat.Run(0.49f * impulse + 0.096f * noise * gas);
            const float high = edge.Run(0.51f * impulse + 0.16f * noise * bright);
            const float rush = 1.16f * wind * gas + bite * (noise - wind) * bright;
            const float raw = 0.91f * pulse + chest * body * low + 0.23f * mid + 0.17f * high + rush;
            dc += dcRate * (raw - dc);
            const float sample = (raw - dc) * pressure;
            const float limited = sample / std::sqrt(1.f + sample * sample);
            bias += dcRate * (limited - bias);
            const float fade = std::min(1.f, static_cast<float>(Samples - 1 - i) / Fade);
            out[i] = static_cast<std::int16_t>(std::clamp((limited - bias) * fade * 24576.f, -32767.f, 32767.f));
            pulse *= pulseDecay;
            bright *= edgeDecay;
            gas *= gasDecay;
        }
        return true;
    }
}
