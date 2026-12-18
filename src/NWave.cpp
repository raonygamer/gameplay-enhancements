#include <gameplay/NWave.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace gameplay
{
    namespace
    {
        /// Whitham's factor of the peak overpressure.
        constexpr float PeakFactor = 0.53f;
        /// Whitham's factor of the duration.
        constexpr float DurationFactor = 1.82f;
        /// The band a rendered wave keeps, as a fraction of the sample rate: just under the Nyquist frequency.
        constexpr double Cutoff = 0.45;
        /// Entries of the transition tables a sample.
        constexpr std::size_t Steps = 64;
        /// Entries of each transition table: Spread samples on either side of the shock, and the shock's own.
        constexpr std::size_t Entries = 2 * NWave::Spread * Steps + 1;
        /// The largest 16-bit sample.
        constexpr double FullScale = 32767.0;

        /// A shock's band-limited transitions, tabulated from Spread samples before it to Spread after.
        ///
        /// Step is the integral of a Blackman-windowed sinc low-pass at Cutoff, scaled to rise from 0 to 1: a step
        /// with nothing above the band. Ramp is Step's integral, the same for a ramp that starts at the shock.
        /// Past the tables a step is 1 and a ramp rises by one a sample.
        struct Transition
        {
            std::array<float, Entries> Step = {}; ///< The step, by Steps entries a sample.
            std::array<float, Entries> Ramp = {}; ///< The ramp, by Steps entries a sample.

            /// Integrates the kernel.
            Transition() noexcept
            {
                constexpr double Half = static_cast<double>(NWave::Spread);
                std::array<double, Entries> kernel = {};
                for (std::size_t entry = 0; entry < Entries; ++entry)
                {
                    const double x = static_cast<double>(entry) / Steps - Half;
                    const double phase = std::numbers::pi * 2.0 * Cutoff * x;
                    const double sinc = phase != 0.0 ? std::sin(phase) / phase : 1.0;
                    const double window = 0.42 + 0.5 * std::cos(std::numbers::pi * x / Half) + 0.08 * std::cos(2.0 * std::numbers::pi * x / Half);
                    kernel[entry] = 2.0 * Cutoff * sinc * window;
                }
                std::array<double, Entries> step = {};
                for (std::size_t entry = 1; entry < Entries; ++entry)
                {
                    step[entry] = step[entry - 1] + (kernel[entry - 1] + kernel[entry]) / (2.0 * Steps);
                }
                const double total = step.back();
                double ramp = 0.0;
                for (std::size_t entry = 0; entry < Entries; ++entry)
                {
                    if (entry > 0)
                    {
                        ramp += (step[entry - 1] + step[entry]) / (2.0 * Steps * total);
                    }
                    Step[entry] = static_cast<float>(step[entry] / total);
                    Ramp[entry] = static_cast<float>(ramp);
                }
            }

            /// @param x Samples from the shock.
            /// @return The band-limited step there.
            double GetStep(double x) const noexcept
            {
                const double position = (x + static_cast<double>(NWave::Spread)) * Steps;
                if (position <= 0.0)
                {
                    return 0.0;
                }
                if (position >= static_cast<double>(Entries - 1))
                {
                    return 1.0;
                }
                return Interpolate(Step, position);
            }

            /// @param x Samples from the shock.
            /// @return The band-limited ramp there, in samples.
            double GetRamp(double x) const noexcept
            {
                const double position = (x + static_cast<double>(NWave::Spread)) * Steps;
                if (position <= 0.0)
                {
                    return 0.0;
                }
                if (position >= static_cast<double>(Entries - 1))
                {
                    return Ramp.back() + x - static_cast<double>(NWave::Spread);
                }
                return Interpolate(Ramp, position);
            }

            /// @param table A table.
            /// @param position An entry's position between the first and the last, with its fraction.
            /// @return The table there, linearly between its entries.
            static double Interpolate(const std::array<float, Entries>& table, double position) noexcept
            {
                const auto entry = static_cast<std::size_t>(position);
                const double fraction = position - static_cast<double>(entry);
                return table[entry] + (table[entry + 1] - table[entry]) * fraction;
            }
        };

        /// @return The transitions, worked out on first use.
        const Transition& GetTransition() noexcept
        {
            static const Transition transition;
            return transition;
        }
    }

    NWave NWave::Find(float mach, float miss, float diameter, float length, float pressure, float soundSpeed) noexcept
    {
        if (!(mach > 1.f) || !(miss > 0.f) || !(diameter > 0.f) || !(length > 0.f) || !(pressure > 0.f) || !(soundSpeed > 0.f))
        {
            return {};
        }
        const float excess = mach * mach - 1.f;
        const float slenderness = std::pow(length, 0.25f);
        NWave wave = {};
        wave.Peak = PeakFactor * pressure * std::pow(excess, 0.125f) * diameter / (std::pow(miss, 0.75f) * slenderness);
        wave.Duration = DurationFactor * mach * std::pow(miss, 0.25f) * diameter / (soundSpeed * std::pow(excess, 0.375f) * slenderness);
        return wave;
    }

    std::size_t NWave::Render(std::span<std::int16_t> samples, float rate, float amplitude) const noexcept
    {
        const double between = static_cast<double>(Duration) * rate;
        std::size_t count = 0;
        if (Peak > 0.f && between > 0.0 && amplitude > 0.f)
        {
            const Transition& transition = GetTransition();
            const double scale = std::min(amplitude, 1.f) * FullScale;
            count = std::min(static_cast<std::size_t>(std::ceil(between)) + 2 * Spread + 1, samples.size());
            for (std::size_t sample = 0; sample < count; ++sample)
            {
                // A step up at the front shock, a ramp down to the rear one, and a step back up there.
                const double x = static_cast<double>(sample) - static_cast<double>(Spread);
                const double fall = (transition.GetRamp(x) - transition.GetRamp(x - between)) * 2.0 / between;
                const double value = transition.GetStep(x) - fall + transition.GetStep(x - between);
                samples[sample] = static_cast<std::int16_t>(std::clamp(std::round(value * scale), -FullScale - 1.0, FullScale));
            }
        }
        std::fill(samples.begin() + static_cast<std::ptrdiff_t>(count), samples.end(), std::int16_t{ 0 });
        return count;
    }
}
