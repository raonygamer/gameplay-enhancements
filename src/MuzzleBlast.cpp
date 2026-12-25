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
            float Timing;            ///< Spacing of the attack peaks and length of the body.
            float Weight;            ///< Low-band amplitude.
            float Presence;          ///< Strength and sustain of the discharge relative to the base voice.
            float Boom = 0.f;        ///< Additional weight and length of the low return.
            float Punch = 0.f;       ///< Curvature added below the attack ceiling.
            float Bite = 0.f;        ///< Strength and sustain of the high, narrow opening noise.
        };

        /// @param weapon The projectile table's weapon ID.
        /// @return The report's character, with a neutral response for custom guns.
        Voice Voicing(std::string_view weapon) noexcept
        {
            static constexpr Voice Voices[] = {
                { "BG1_GK1", 124, 1490, 1.42f, 1.10f, 1.45f, 1.56f, 0.30f, 0.46f },
                { "BG1_PST", 106, 930, 1.01f, 1.34f, 1.57f, 1.52f, 0.33f, 0.50f },
                { "BG1_MGN", 95, 1240, 1.27f, 1.90f, 2.04f, 1.91f, 0.86f, 0.39f },
                { "BG1_SMG", 115, 1760, 1.53f, 1.00f, 1.28f, 1.37f, 0.f, 0.29f, 1.f },
                { "BG1_SM3", 108, 1490, 1.58f, 0.83f, 1.24f, 1.44f, 0.f, 0.28f, 1.f },
                { "BG1_MP1", 94, 1080, 1.14f, 1.00f, 1.36f, 1.35f, 0.f, 0.36f, 1.16f },
                { "BG1_P90", 116, 1920, 1.48f, 0.91f, 0.99f, 1.15f, 0.f, 0.15f, 1.f },
                { "BG1_ASR", 103, 1240, 1.32f, 0.82f, 1.00f, 0.82f },
                { "BG1_M16", 84, 1080, 0.76f, 1.19f, 1.08f, 0.96f },
                { "BG1_HVY", 82, 1470, 0.82f, 1.07f, 1.34f, 0.70f, 0.22f, 0.12f },
                { "BG1_AK1", 76, 870, 0.90f, 1.08f, 1.18f, 1.20f, 0.f, 0.12f },
                { "BG1_SHG", 90, 1320, 1.47f, 1.09f, 1.52f, 1.38f, 0.92f, 0.64f },
                { "BG1_RM1", 76, 874, 0.84f, 1.32f, 1.65f, 1.43f, 0.97f, 0.60f },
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

        /// Finish the discharge with decaying, independently excited bands.
        /// Room reflections belong to the mixer, so no part of the attack is replayed.
        ///
        /// @param out Main discharge and storage for its decay.
        /// @param seed Excitation independent of the attack.
        /// @param voice Low resonance and strength of the report.
        /// @param duration Relative decay time.
        /// @param pressure Round and barrel amplitude.
        void Tail(std::span<std::int16_t> out, std::uint32_t seed, const Voice& voice, float duration, float pressure) noexcept
        {
            constexpr auto Millisecond = MuzzleBlast::Rate / 1000;
            constexpr auto Start = 58 * Millisecond;
            constexpr auto Fade = 40 * Millisecond;
            Band weight(voice.Bass, 0.82f);
            Band gas(0.70f * voice.Bark, 0.68f);
            const float decay = Decay(0.14f * duration);
            const float lowDecay = Decay(0.156f * duration + 0.054f * voice.Boom);
            float level = 1800.f * pressure;
            float lowLevel = (1700.f + 1600.f * voice.Boom) * pressure;
            float previous = 0.f;
            float older = 0.f;
            for (std::size_t i = Start; i < out.size(); ++i)
            {
                const float noise = Noise(seed);
                const float difference = noise - older;
                older = previous;
                previous = noise;
                const float rise = std::min(1.f, static_cast<float>(i - Start) / (34 * Millisecond));
                const float tail = level * gas.Run(difference) + lowLevel * weight.Run(difference);
                const float room = 1.f - std::abs(static_cast<float>(out[i])) / 31000.f;
                const float fade = std::min(1.f, static_cast<float>(out.size() - 1 - i) / Fade);
                out[i] = static_cast<std::int16_t>(std::clamp(out[i] + room * rise * tail, -31000.f, 31000.f) * fade);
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
            const float loss = Decay(0.00165f);
            float level = 3.3f * pressure;
            float previous = 0.f;
            float older = 0.f;
            for (auto& sample : front)
            {
                const float noise = Noise(seed);
                const float value = level * (pulse.Run() + snap.Run(noise - older));
                sample = static_cast<std::int16_t>(30300.f * value / std::sqrt(1.f + value * value));
                older = previous;
                previous = noise;
                level *= loss;
            }
        }

        /// Give the revolver a low impact followed by a broader pressure swell.
        ///
        /// @param out Main discharge after the cylinder snap, before the diffuse reflections.
        /// @param variation Per-shot timing scale.
        /// @param pressure Relative strength of the round.
        void RevolverLayers(std::span<std::int16_t> out, float variation, float pressure) noexcept
        {
            constexpr auto Millisecond = MuzzleBlast::Rate / 1000;
            constexpr auto Length = 72 * Millisecond;
            const auto delay = static_cast<std::size_t>(69.f * Millisecond * variation);
            Pulse impact(28700.f * pressure, 0.0037f * variation);
            Pulse swell(19500.f * pressure, 0.006f * variation);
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
                    const float rise = std::min(1.f, static_cast<float>(i) / (2 * Millisecond));
                    mix(out[i + delay], rise * swell.Run());
                }
            }
        }

        /// Keep the pressure front clear of the noise that follows. Both halves
        /// enclose the same area, with twice as long for the pressure to recover.
        ///
        /// @param out Dry discharge at the mixer rate.
        /// @param spread Relative duration of the muzzle impulse.
        /// @param edge Brightness of the opening noise.
        /// @param amplitude Peak of the pressure front in PCM units.
        /// @param suppressed Whether the muzzle has a suppressor fitted.
        void ShapeFront(std::span<std::int16_t> out, float spread, float edge, float amplitude, bool suppressed) noexcept
        {
            const float rise = (suppressed ? 0.011f : 0.0095f) * spread / std::sqrt(edge);
            const auto length = std::min(out.size(), static_cast<std::size_t>(MuzzleBlast::Rate * rise));
            const float step = 1.f / (MuzzleBlast::Rate * (suppressed ? 0.00025f : 0.00042f) * spread);
            for (std::size_t i = 0; i < length; ++i)
            {
                const float age = static_cast<float>(i) * step;
                const float recovery = std::clamp((age - 1.f) * 0.5f, 0.f, 1.f);
                const float pulse = std::max(0.f, 1.f - age) - 1.5f * recovery * (1.f - recovery);
                const float t = static_cast<float>(i) / length;
                const float mix = 0.10f + 0.90f * t * t * (3.f - 2.f * t);
                out[i] = static_cast<std::int16_t>(amplitude * pulse + out[i] * mix * (1.f - std::abs(pulse)));
            }
        }

        /// Mix the movement of the action under the muzzle report and the shorter
        /// contact as it closes. Each has its own excitation and resonance.
        ///
        /// @param out Direct sound before room effects.
        /// @param seed Noise independent of the muzzle.
        /// @param voice Gun that fired.
        /// @param spread Time scale of the cycle.
        void CycleAction(std::span<std::int16_t> out, std::uint32_t seed, const Voice& voice, float spread) noexcept
        {
            constexpr auto Rate = MuzzleBlast::Rate;
            const auto contact = [&](float delay, float pitch, float decay, float gain)
            {
                const auto start = static_cast<std::size_t>(delay * spread * Rate);
                const auto end = std::min(out.size(), start + static_cast<std::size_t>(6.f * decay * Rate));
                Band slide(voice.Bark * pitch, 2.7f);
                Band stop(2700.f + 1200.f * voice.Edge, 4.2f);
                const float loss = Decay(decay);
                float previous = 0.f;
                float older = 0.f;
                for (std::size_t i = start; i < end; ++i)
                {
                    const float noise = Noise(seed);
                    const float difference = noise - older;
                    older = previous;
                    previous = noise;
                    const float value = 0.78f * slide.Run(difference) + 0.62f * stop.Run(difference);
                    const float fade = std::min(1.f, static_cast<float>(end - 1 - i) / (Rate / 200));
                    const float room = 1.f - std::abs(static_cast<float>(out[i])) / 31000.f;
                    out[i] += static_cast<std::int16_t>(room * gain * fade * std::clamp(value, -2.f, 2.f));
                    gain *= loss;
                }
            };
            contact(0.010f + 0.001f * Noise(seed), 0.92f, 0.008f, 6500.f);
            contact(0.055f + 0.016f * voice.Timing + 0.002f * Noise(seed), 1.35f, 0.0046f, 6500.f);
        }
    }

    float MuzzleBlast::WorldGain(float distance, float reference, float originalRange, float trim, float requested) noexcept
    {
        if (!(trim > 0.f && requested > 0.f))
        {
            return 0.f;
        }
        const float end = std::max(originalRange, Range);
        const float radius = std::max(20.f, 2.f * reference);
        const float pressure = radius / std::hypot(radius, distance);
        const float fade = std::clamp(4.f * (end - distance) / end, 0.f, 1.f);
        // The game ducks competing shots before mixing (0x14E312, 0x14AF94).
        // Remove the stock recording trim and halve both losses in dB. Leave
        // the end-of-range fade and the user's mixer levels outside that curve.
        const float priority = std::min(1.f, requested / trim);
        return std::sqrt(priority * pressure) * fade;
    }

    /// @note BLACK maps the weapon name to its silver first-person bank at 0x1D4F4F (0x1B6030).
    ///       The report carries that bank's key while the fire mode keeps the weapon's original key.
    ///       The bonus rifle BG1_BNS has its own profile. Suppressed samples use separate SG1 keys.
    MuzzleBlast::Report MuzzleBlast::FindReport(const ProjectileTable& table, std::uint64_t sample) noexcept
    {
        using black::ResourceKey;
        // The first four base-40 digits identify the bank. SG1_ is followed by
        // SG2 because the underscore is the last digit. Keep the suffix intact.
        constexpr auto Quiet = *ResourceKey::Encode("SG1_");
        constexpr auto Normal = *ResourceKey::Encode("BG1_");
        const bool suppressed = sample >= Quiet && sample < *ResourceKey::Encode("SG2");
        if (suppressed)
        {
            sample = sample - Quiet + Normal;
        }
        if (const auto* exact = table.Find(sample))
        {
            return { exact, suppressed };
        }
        switch (sample)
        {
        case *ResourceKey::Encode("BG1_PS5"):
            return { table.Find(*ResourceKey::Encode("BG1_PST")), suppressed };
        case *ResourceKey::Encode("BG1_GK5"):
            return { table.Find(*ResourceKey::Encode("BG1_GK1")), suppressed };
        case *ResourceKey::Encode("BG1_MG5"):
            return { table.Find(*ResourceKey::Encode("BG1_MGN")), suppressed };
        case *ResourceKey::Encode("BG1_SH5"):
            return { table.Find(*ResourceKey::Encode("BG1_SHG")), suppressed };
        case *ResourceKey::Encode("BG1_RM5"):
            return { table.Find(*ResourceKey::Encode("BG1_RM1")), suppressed };
        case *ResourceKey::Encode("BG1_SM5"):
            return { table.Find(*ResourceKey::Encode("BG1_SMG")), suppressed };
        case *ResourceKey::Encode("BG1_MC5"):
            return { table.Find(*ResourceKey::Encode("BG1_SM3")), suppressed };
        case *ResourceKey::Encode("BG1_MP5"):
            return { table.Find(*ResourceKey::Encode("BG1_MP1")), suppressed };
        case *ResourceKey::Encode("BG1_P95"):
            return { table.Find(*ResourceKey::Encode("BG1_P90")), suppressed };
        case *ResourceKey::Encode("BG1_AS5"):
            return { table.Find(*ResourceKey::Encode("BG1_ASR")), suppressed };
        case *ResourceKey::Encode("BG1_AK5"):
            return { table.Find(*ResourceKey::Encode("BG1_AK1")), suppressed };
        case *ResourceKey::Encode("BG1_M45"):
            return { table.Find(*ResourceKey::Encode("BG1_M16")), suppressed };
        case *ResourceKey::Encode("BG1_HV5"):
            return { table.Find(*ResourceKey::Encode("BG1_HVY")), suppressed };
        case *ResourceKey::Encode("BG1_SN5"):
            return { table.Find(*ResourceKey::Encode("BG1_SNR")), suppressed };
        default:
            return {};
        }
    }

    bool MuzzleBlast::Render(std::span<std::int16_t> out, const ProjectileTable::Projectile& projectile, std::uint32_t seed, bool suppressed) noexcept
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
        const auto tailSeed = seed * 0x85ebca6bu;
        auto voice = Voicing(projectile.Weapon);
        const float variation = 1.f + 0.055f * Noise(seed);
        // Detune the bright attack and the body independently of the level.
        voice.Bark *= 1.f + 0.068f * Noise(seed);
        voice.Edge *= 1.f + 0.060f * Noise(seed);
        voice.Timing *= 1.f + 0.045f * Noise(seed);
        const float span = std::clamp(projectile.Blast->BarrelLength, 0.09f, 0.8f);
        const float pressure = std::min(2.f, projectile.Blast->PressureScale);
        const float fast = std::clamp((projectile.Speed - 330.f) / 620.f, 0.f, 1.f);
        const float width = std::clamp((projectile.Diameter - 0.005f) / 0.004f, 0.f, 1.f);
        const float buck = projectile.Round == "00_buck" ? 1.f : 0.f;
        const float weight = std::clamp((projectile.Length - 0.012f) / 0.024f, 0.f, 1.f);
        const float body = (0.40f + 0.7f * span + 0.54f * weight + 0.84f * buck) * variation;
        const bool cycle = suppressed && voice.Weapon != "BG1_MGN" && voice.Weapon != "BG1_RM1";
        const bool revolver = !suppressed && voice.Weapon == "BG1_MGN";
        if (revolver)
        {
            const auto gap = static_cast<std::size_t>(0.007f * Rate * variation);
            CylinderGap(out.first(gap), seed, pressure);
            out = out.subspan(gap);
        }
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
        // Clusters of short pressure peaks shape the front. Two independent excitations
        // keep their bright edges from tracking the lower, slower pressure fluctuations.
        std::array<std::size_t, 12> surges{};
        for (std::size_t j = 0; j < surges.size(); ++j)
        {
            const float delay = static_cast<float>(j) + 1.f + 0.45f * Noise(seed);
            surges[j] = static_cast<std::size_t>(scaledRate * voice.Timing * delay * (0.0015f + 0.00025f * delay));
        }
        const float duration = spread * voice.Timing * (suppressed ? 0.72f : 1.f);
        const float edgeLoss = Decay(0.0023f * body * voice.Timing);
        const float rushLoss = Decay((0.016f + 0.007f * voice.Bite) * duration);
        const float sustain = 0.004f + 0.009f * presence;
        // Let the muzzle noise recede before the action closes.
        const float release = cycle ? 0.56f : 1.f;
        const float gasLoss = Decay((0.032f * duration + sustain) * release);
        const float barkLoss = Decay((0.053f * duration + sustain) * release);
        const float midLoss = Decay(0.088f * spread + sustain + 0.045f * voice.Boom);
        const float bassLoss = Decay(0.109f * spread + sustain + 0.040f * voice.Boom);
        const float swellAt = scaledRate * (0.005f + 0.002f * Noise(seed));
        const float rise = 1.f / (scaledRate * 0.009f);
        const float dcRate = 1.f - std::exp(-Radians * 32.f);
        const float smoothing = 1.f - std::exp(-Radians * (10700.f + 1300.f * presence));
        const float drive = (suppressed ? 0.63f : 1.31f) * pressure * (1.f + 0.24f * presence);
        // Widen the soft knee for stronger voices. Both bands can peak at
        // once, but the curve always reaches 1.4 with zero slope.
        const float kneeExtension = 0.12f * presence + 0.065f * voice.Boom;
        const float knee = 1.f - kneeExtension;
        const float ceiling = 1.8f + kneeExtension;
        const float curvature = 0.25f / (0.4f + kneeExtension);
        float punch = voice.Punch;
        const float punchLoss = Decay(0.25f);
        float sharp = 0.94f * colour + 0.45f * presence;
        float rush = (0.44f + 0.24f * voice.Bite) * voice.Edge + 0.18f * presence;
        float hiss = 0.40f * voice.Edge + 0.13f * presence;
        float barkGain = 0.54f + 0.18f * presence;
        float mid = 0.21f + 0.11f * presence + 0.25f * voice.Boom;
        // Suppress the low return most. On self-loading weapons, leave enough
        // midrange for the report to carry through the cycling action.
        float front = 30200.f;
        float bassDrive = drive * voice.Weight;
        if (suppressed)
        {
            front = cycle ? 23600.f : 19000.f;
            bassDrive *= cycle ? 0.39f : 0.53f;
            barkGain *= cycle ? 0.87f : 0.70f;
            sharp *= 0.80f;
            mid *= 0.40f;
        }
        const float surgeGain = suppressed ? 0.64f : 1.f;
        // Excite the low resonance with the muzzle front before the turbulent tail.
        bass.Run(-0.19f);
        float deep = 0.67f + 0.07f * weight + 0.14f * buck;
        std::array<float, 4> history{};
        std::size_t next = 0;
        float dc = 0.f;
        float smooth = 0.f;
        // Crossfade the direct pressure band into the decaying noise.
        const auto fadeEnd = suppressed ? std::min(out.size(), Rate / 4) : Rate * 23 / 100 + static_cast<std::size_t>(0.131f * Rate * voice.Boom);
        const auto direct = std::min(out.size(), fadeEnd);
        const float fadeLength = suppressed ? Rate / 25 : Rate / 20 + 0.082f * Rate * voice.Boom;
        // The soft knee peaks at 1.4. Use the same PCM scale for both reports,
        // leaving headroom for the action mixed after the discharge.
        constexpr float OutputGain = 21400.f;
        for (std::size_t i = 0; i < direct; ++i)
        {
            if (next < surges.size() && i == surges[next])
            {
                sharp += surgeGain * (0.54f + 0.24f * Noise(seed) + 0.36f * presence) * (1.f - 0.088f * static_cast<float>(next));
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
            const float fade = std::min(1.f, static_cast<float>(fadeEnd - 1 - i) / fadeLength);
            const float magnitude = std::min(ceiling, std::abs(smooth));
            const float excess = std::max(0.f, magnitude - knee);
            const float kneePeak = magnitude - curvature * excess * excess;
            const float peak = kneePeak + punch * kneePeak * (1.f - kneePeak / 1.4f);
            out[i] = static_cast<std::int16_t>(std::copysign(peak, smooth) * fade * OutputGain);
            sharp = sharp > 1e-12f ? sharp * edgeLoss : 0.f;
            punch *= punchLoss;
            rush *= rushLoss;
            hiss *= gasLoss;
            barkGain *= barkLoss;
            mid *= midLoss;
            deep *= bassLoss;
        }
        std::ranges::fill(out.subspan(direct), 0);
        if (!revolver)
        {
            ShapeFront(out, spread, voice.Edge, front * std::min(1.f, 1.2f * std::sqrt(pressure)), suppressed);
        }
        if (suppressed)
        {
            if (cycle)
            {
                CycleAction(out.first(direct), tailSeed, voice, spread);
            }
            return true;
        }
        if (revolver)
        {
            RevolverLayers(out, variation, pressure);
        }
        Tail(out, tailSeed, voice, std::clamp(duration, 0.78f, 1.32f), pressure * (1.f + 0.31f * presence));
        return true;
    }
}
