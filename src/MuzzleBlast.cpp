#include <gameplay/MuzzleBlast.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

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

        /// Acoustic character of the action and muzzle, before barrel and round modulation.
        struct Voice
        {
            std::string_view Weapon; ///< Normal weapon ID, independent of the sample bank.
            float Bass;              ///< Centre of the low pressure band in Hz.
            float Bark;              ///< Main resonance in Hz.
            float Edge;              ///< Brightness and strength of the initial crack.
            float Timing;            ///< Spacing and decay of the short reflections.
            float Weight;            ///< Low-band amplitude.
            float Presence;          ///< Strength and sustain of the discharge relative to the base voice.
            float Boom = 0.f;        ///< Additional weight and length of the low return.
        };

        /// @param weapon The projectile table's weapon ID.
        /// @return The report's character, with a neutral response for custom guns.
        Voice Voicing(std::string_view weapon) noexcept
        {
            static constexpr Voice Voices[] = {
                { "BG1_GK1", 127, 1460, 1.36f, 1.00f, 1.34f, 1.31f, 0.17f },
                { "BG1_PST", 110, 890, 0.90f, 1.27f, 1.44f, 1.20f, 0.20f },
                { "BG1_MGN", 100, 1190, 1.20f, 1.87f, 1.92f, 1.76f, 0.83f },
                { "BG1_SMG", 114, 1560, 1.28f, 1.01f, 1.24f, 1.12f },
                { "BG1_SM3", 107, 1040, 1.34f, 0.76f, 1.20f, 1.25f },
                { "BG1_MP1", 91, 815, 0.76f, 0.96f, 1.30f, 0.98f },
                { "BG1_P90", 115, 1730, 1.28f, 0.85f, 0.92f, 0.90f },
                { "BG1_ASR", 103, 1240, 1.32f, 0.82f, 1.00f, 0.82f },
                { "BG1_M16", 84, 1080, 0.76f, 1.19f, 1.08f, 0.96f },
                { "BG1_HVY", 95, 1330, 0.77f, 0.96f, 1.19f, 0.00f },
                { "BG1_AK1", 74, 805, 0.69f, 1.09f, 1.18f, 1.12f },
                { "BG1_SHG", 97, 1280, 1.42f, 1.02f, 1.35f, 1.08f, 0.91f },
                { "BG1_RM1", 81, 810, 0.73f, 1.27f, 1.49f, 1.18f, 1.08f },
                { "BG1_SNR", 68, 962, 1.15f, 1.56f, 1.52f, 1.49f, 1.00f },
            };
            if (weapon == "BG1_BNS")
            {
                weapon = "BG1_M16";
            }
            for (const auto& voice : Voices)
            {
                if (weapon == voice.Weapon)
                {
                    return voice;
                }
            }
            return { weapon, 95, 670, 1.f, 1.f, 1.f, 0.f };
        }

        /// Return scattered copies of the report to the same spatial voice. Dense
        /// reflections carry the weapon's own spectrum as the treble dies away.
        ///
        /// @param out Dry attack and storage for the fading reflections.
        /// @param seed Per-shot jitter for the reflection times.
        /// @param duration Relative decay time of this weapon.
        /// @param pressure Round and barrel amplitude feeding the diffuse field.
        /// @param boom Extra level and decay of the low return.
        void Reflections(std::span<std::int16_t> out, std::uint32_t seed, float duration, float pressure, float boom) noexcept
        {
            constexpr auto Rate = MuzzleBlast::Rate;
            constexpr std::size_t Millisecond = Rate / 1000;
            constexpr std::size_t Start = 58 * Millisecond;
            constexpr std::size_t Fade = 40 * Millisecond;
            const auto delay = [&](float ms)
            {
                return static_cast<std::size_t>((ms + 3.f * Noise(seed)) * Millisecond);
            };
            const auto early = delay(43.f);
            const auto middle = delay(69.f);
            const auto late = delay(99.f);
            const auto far = delay(137.f);
            const float decay = Decay(0.182f * duration);
            float level = 7000.f * pressure;
            const float lowDecay = Decay(0.182f * duration + 0.074f * boom);
            float lowLevel = level * 5.4f * boom;
            const float roomScale = boom > 0.f ? 1.f / 31000.f : 1.f / 32768.f;
            float low = 0.f;
            float band = 0.f;
            float reflected = 0.f;
            for (std::size_t i = Start; i < out.size(); ++i)
            {
                float echo = 0.13f * out[i - early];
                if (i >= middle)
                {
                    echo -= 0.20f * out[i - middle];
                }
                if (i >= late)
                {
                    echo += 0.18f * out[i - late];
                }
                if (i >= far)
                {
                    echo -= 0.13f * out[i - far];
                }
                // Darken each return. Add diffuse noise between arrivals to break up the repeats.
                reflected += 0.36f * (echo - reflected);
                band += 0.19f * (Noise(seed) - band);
                low += 0.021f * (band - low);
                const float rise = std::min(1.f, static_cast<float>(i - Start) / (24 * Millisecond));
                const float wet = reflected + level * (band + 3.8f * low) + lowLevel * low;
                const float room = 1.f - std::abs(static_cast<float>(out[i])) * roomScale;
                const float mix = out[i] + room * rise * wet;
                const float fade = std::min(1.f, static_cast<float>(out.size() - 1 - i) / Fade);
                out[i] = static_cast<std::int16_t>(std::clamp(mix * fade, -31000.f, 31000.f));
                level *= decay;
                lowLevel *= lowDecay;
            }
        }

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

        /// The revolver opens with a narrow, fast-decaying snap. Leave a short dip
        /// before the full report so it stays audible over the low pressure band.
        ///
        /// @param front Leading samples reserved for the cylinder gap.
        /// @param seed Excitation for this shot.
        /// @param pressure Strength of the discharge.
        void CylinderGap(std::span<std::int16_t> front, std::uint32_t seed, float pressure) noexcept
        {
            Band snap(4100.f, 1.3f);
            Pulse pulse(3.f, 0.00013f);
            const float loss = Decay(0.0019f);
            float level = 2.2f * pressure;
            float previous = 0.f;
            float older = 0.f;
            for (auto& sample : front)
            {
                const float noise = Noise(seed);
                const float value = level * (pulse.Run() + snap.Run(noise - older));
                sample = static_cast<std::int16_t>(26000.f * value / std::sqrt(1.f + value * value));
                older = previous;
                previous = noise;
                level *= loss;
            }
        }

        /// Give the revolver a short low impact and a single darker return.
        ///
        /// @param out Main discharge after the cylinder snap, before the diffuse reflections.
        /// @param variation Per-shot timing scale.
        /// @param pressure Relative strength of the round.
        void RevolverLayers(std::span<std::int16_t> out, float variation, float pressure) noexcept
        {
            constexpr auto Millisecond = MuzzleBlast::Rate / 1000;
            constexpr auto Length = 72 * Millisecond;
            const auto delay = static_cast<std::size_t>(117.f * Millisecond * variation);
            Pulse impact(22500.f * pressure, 0.0032f * variation);
            float filtered = 0.f;
            const auto mix = [](std::int16_t& sample, float layer)
            {
                const float room = 1.f - std::abs(static_cast<float>(sample)) / 31000.f;
                sample = static_cast<std::int16_t>(sample + room * std::clamp(layer, -31000.f, 31000.f));
            };
            for (std::size_t i = 0; i < std::min(Length, out.size()); ++i)
            {
                mix(out[i], impact.Run());
                if (i + delay < out.size())
                {
                    filtered += 0.28f * (out[i] - filtered);
                    const float decay = 1.f - static_cast<float>(i) / Length;
                    mix(out[i + delay], 0.69f * decay * filtered);
                }
            }
        }
    }

    float MuzzleBlast::WorldGain(float distance, float reference, float originalRange, float trim) noexcept
    {
        const float end = std::max(originalRange, Range);
        // Smooth the near field without a flat spot or a singularity at the ear.
        // Beyond it, pressure halves each time the distance doubles.
        // The AK, MP5 and SPAS use a 10 m near distance. Double that radius
        // to carry the report farther without adding gain at the source.
        const float radius = std::max(20.f, 2.f * reference);
        const float pressure = radius / std::hypot(radius, distance);
        const float fade = std::clamp(4.f * (end - distance) / end, 0.f, 1.f);
        return pressure * fade / std::max(1.f, trim);
    }

    /// @note BLACK maps the weapon name to its silver first-person bank at 0x1D4F4F (0x1B6030).
    ///       The report carries that bank's key while the fire mode keeps the weapon's original key.
    ///       The bonus rifle BG1_BNS has its own profile. Suppressed samples use separate SG1 keys.
    const ProjectileTable::Projectile* MuzzleBlast::FindReport(const ProjectileTable& table, std::uint64_t sample) noexcept
    {
        if (const auto* exact = table.Find(sample))
        {
            return exact;
        }
        using black::ResourceKey;
        switch (sample)
        {
        case *ResourceKey::Encode("BG1_PS5"):
            return table.Find(*ResourceKey::Encode("BG1_PST"));
        case *ResourceKey::Encode("BG1_GK5"):
            return table.Find(*ResourceKey::Encode("BG1_GK1"));
        case *ResourceKey::Encode("BG1_MG5"):
            return table.Find(*ResourceKey::Encode("BG1_MGN"));
        case *ResourceKey::Encode("BG1_SH5"):
            return table.Find(*ResourceKey::Encode("BG1_SHG"));
        case *ResourceKey::Encode("BG1_RM5"):
            return table.Find(*ResourceKey::Encode("BG1_RM1"));
        case *ResourceKey::Encode("BG1_SM5"):
            return table.Find(*ResourceKey::Encode("BG1_SMG"));
        case *ResourceKey::Encode("BG1_MC5"):
            return table.Find(*ResourceKey::Encode("BG1_SM3"));
        case *ResourceKey::Encode("BG1_MP5"):
            return table.Find(*ResourceKey::Encode("BG1_MP1"));
        case *ResourceKey::Encode("BG1_P95"):
            return table.Find(*ResourceKey::Encode("BG1_P90"));
        case *ResourceKey::Encode("BG1_AS5"):
            return table.Find(*ResourceKey::Encode("BG1_ASR"));
        case *ResourceKey::Encode("BG1_AK5"):
            return table.Find(*ResourceKey::Encode("BG1_AK1"));
        case *ResourceKey::Encode("BG1_M45"):
            return table.Find(*ResourceKey::Encode("BG1_M16"));
        case *ResourceKey::Encode("BG1_HV5"):
            return table.Find(*ResourceKey::Encode("BG1_HVY"));
        case *ResourceKey::Encode("BG1_SN5"):
            return table.Find(*ResourceKey::Encode("BG1_SNR"));
        default:
            return nullptr;
        }
    }

    bool MuzzleBlast::Render(std::span<std::int16_t> out, const ProjectileTable::Projectile& projectile, std::uint32_t seed) noexcept
    {
        if (out.size() < Minimum || out.size() > Samples || !projectile.Blast || !(projectile.Blast->BarrelLength > 0.f && projectile.Blast->PressureScale > 0.f && projectile.Speed > 0.f && projectile.Diameter > 0.f && projectile.Length > 0.f))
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
        const auto reflectionSeed = seed;
        const auto voice = Voicing(projectile.Weapon);
        const float variation = 1.f + 0.035f * Noise(seed);
        const float span = std::clamp(projectile.Blast->BarrelLength, 0.09f, 0.8f);
        const float pressure = std::min(2.f, projectile.Blast->PressureScale);
        const bool revolver = voice.Weapon == "BG1_MGN";
        if (revolver)
        {
            const auto gap = static_cast<std::size_t>(0.007f * Rate * variation);
            CylinderGap(out.first(gap), seed, pressure);
            out = out.subspan(gap);
        }
        const float fast = std::clamp((projectile.Speed - 330.f) / 620.f, 0.f, 1.f);
        const float width = std::clamp((projectile.Diameter - 0.005f) / 0.004f, 0.f, 1.f);
        const float buck = projectile.Round == "00_buck" ? 1.f : 0.f;
        const float weight = std::clamp((projectile.Length - 0.012f) / 0.024f, 0.f, 1.f);
        const float body = (0.40f + 0.7f * span + 0.54f * weight + 0.84f * buck) * variation;
        const float colour = variation * (1.01f + 0.34f * fast - 0.52f * width * fast - 0.48f * buck);
        const float spread = std::sqrt(body);
        const float presence = voice.Presence;
        Band edge(5200.f * colour * voice.Edge, 0.87f);
        Band gas(2400.f * colour * voice.Edge + 300.f * presence, 1.2f);
        Band bark(voice.Bark / spread, 3.6f / (1.f + 0.42f * presence));
        Band bodyNoise(260.f / spread, 1.15f);
        Band bass(voice.Bass * variation, 1.42f);
        Pulse attack(2.7f, 0.00024f * body);
        Pulse push(1.5f, 0.00082f * body);
        Pulse recovery(0.65f, 0.0011f * body);
        const float scaledRate = body * Rate;
        const auto pushAt = static_cast<std::size_t>(scaledRate * 0.00025f);
        const auto recoverAt = static_cast<std::size_t>(scaledRate * 0.00145f);
        // Clusters of short reflections interrupt the front. Two independent excitations
        // keep their bright edges from tracking the lower, slower pressure fluctuations.
        std::array<std::size_t, 12> surges{};
        for (std::size_t j = 0; j < surges.size(); ++j)
        {
            const float delay = static_cast<float>(j) + 1.f + 0.45f * Noise(seed);
            surges[j] = static_cast<std::size_t>(scaledRate * voice.Timing * delay * (0.0015f + 0.00025f * delay));
        }
        const float duration = spread * voice.Timing;
        const float edgeLoss = Decay(0.0023f * body * voice.Timing);
        const float rushLoss = Decay(0.016f * duration);
        const float sustain = 0.004f + 0.009f * presence;
        const float gasLoss = Decay(0.032f * duration + sustain);
        const float barkLoss = Decay(0.053f * duration + sustain);
        const float midLoss = Decay(0.088f * spread + sustain + 0.045f * voice.Boom);
        const float bassLoss = Decay(0.109f * spread + sustain + 0.040f * voice.Boom);
        const float swellAt = scaledRate * (0.005f + 0.002f * Noise(seed));
        const float rise = 1.f / (scaledRate * 0.009f);
        const float dcRate = 1.f - std::exp(-Radians * 32.f);
        const float smoothing = 1.f - std::exp(-Radians * (10700.f + 1300.f * presence));
        const float drive = 1.31f * pressure * (1.f + 0.24f * presence);
        // Widen the soft knee for stronger voices. Both bands can peak at
        // once, but the curve always reaches 1.4 with zero slope.
        const float kneeExtension = 0.12f * presence + 0.065f * voice.Boom;
        const float knee = 1.f - kneeExtension;
        const float ceiling = 1.8f + kneeExtension;
        const float curvature = 0.25f / (0.4f + kneeExtension);
        float sharp = 0.94f * colour + 0.45f * presence;
        float rush = 0.44f * voice.Edge + 0.18f * presence;
        float hiss = 0.40f * voice.Edge + 0.13f * presence;
        float barkGain = 0.54f + 0.18f * presence;
        float mid = 0.21f + 0.11f * presence + 0.25f * voice.Boom;
        const float bassDrive = drive * voice.Weight;
        // Excite the low resonance with the muzzle front before the turbulent tail.
        bass.Run(-0.19f);
        float deep = 0.67f + 0.07f * weight + 0.09f * buck;
        std::array<float, 4> history{};
        std::size_t next = 0;
        float dc = 0.f;
        float smooth = 0.f;
        // Let the pressure band die away under the reflections.
        const auto direct = Rate * 23 / 100 + static_cast<std::size_t>(0.131f * Rate * voice.Boom);
        const float fadeLength = Rate / 20 + 0.082f * Rate * voice.Boom;
        for (std::size_t i = 0; i < std::min(out.size(), direct); ++i)
        {
            if (next < surges.size() && i == surges[next])
            {
                sharp += (0.54f + 0.24f * Noise(seed) + 0.36f * presence) * (1.f - 0.088f * static_cast<float>(next));
                ++next;
            }
            const float bright = Noise(seed);
            const float dark = Noise(seed);
            const auto index = 2 * (i % 2);
            const float high = bright - history[index];
            const float low = dark - history[index + 1];
            history[index] = bright;
            history[index + 1] = dark;
            const float age = (static_cast<float>(i) - swellAt) * rise;
            const float swell = std::max(0.f, 1.f - std::abs(age - 1.f));
            const float thump = std::max(0.f, 1.f - std::abs(age * 0.63f - 1.f));
            float raw = attack.Run();
            if (i >= pushAt)
            {
                raw += push.Run();
            }
            if (i >= recoverAt)
            {
                raw += recovery.Run();
            }
            raw += edge.Run(high) * (sharp * voice.Edge + rush) + gas.Run(high) * (hiss + 0.4f * sharp);
            raw += bark.Run(low) * (barkGain + 0.38f * swell) + bodyNoise.Run(low) * (mid + 0.33f * swell);
            // Limit the pressure band separately so the initial crack cannot duck it.
            const float bottom = bass.Run(low) * (deep + 0.49f * thump) * bassDrive;
            const float sample = raw * drive;
            const float limited = sample / std::sqrt(1.f + sample * sample) + 1.24f * bottom / std::sqrt(1.f + bottom * bottom);
            dc += dcRate * (limited - dc);
            smooth += smoothing * (limited - dc - smooth);
            const float fade = std::min(1.f, static_cast<float>(direct - 1 - i) / fadeLength);
            const float magnitude = std::min(ceiling, std::abs(smooth));
            const float excess = std::max(0.f, magnitude - knee);
            const float peak = magnitude - curvature * excess * excess;
            out[i] = static_cast<std::int16_t>(std::copysign(peak, smooth) * fade * 21400.f);
            sharp = sharp > 1e-12f ? sharp * edgeLoss : 0.f;
            rush *= rushLoss;
            hiss *= gasLoss;
            barkGain *= barkLoss;
            mid *= midLoss;
            deep *= bassLoss;
        }
        if (out.size() > direct)
        {
            std::ranges::fill(out.subspan(direct), 0);
        }
        if (revolver)
        {
            RevolverLayers(out, variation, pressure);
        }
        Reflections(out, reflectionSeed, std::clamp(duration, 0.78f, 1.32f), pressure * (1.f + 0.31f * presence), voice.Boom);
        return true;
    }
}
