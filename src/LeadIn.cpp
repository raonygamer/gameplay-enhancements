#include <gameplay/LeadIn.hpp>

#include <algorithm>
#include <cstdlib>

namespace gameplay
{
    float LeadIn::Measure(std::span<const std::int16_t> samples, std::uint32_t rate) noexcept
    {
        int peak = 0;
        for (const std::int16_t sample : samples)
        {
            peak = std::max(peak, std::abs(static_cast<int>(sample)));
        }
        if (peak == 0 || rate == 0)
        {
            return 0.f;
        }
        const float audible = static_cast<float>(peak) * AudibleShare;
        const auto heard = std::ranges::find_if(samples, [audible](std::int16_t sample)
        {
            return static_cast<float>(std::abs(static_cast<int>(sample))) >= audible;
        });
        return static_cast<float>(heard - samples.begin()) / static_cast<float>(rate);
    }
}
