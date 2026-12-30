#include <gameplay/ai/Reaction.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay::ai
{
    namespace
    {
        /// @param from Initial angle in degrees.
        /// @param to Requested angle in degrees.
        /// @return Shortest signed displacement across the wrap at 180 degrees.
        float Arc(float from, float to) noexcept
        {
            return std::remainder(to - from, 360.f);
        }
    }

    bool Reaction::Turn(const Angles& before, Angles& after, float desired, std::int32_t target, float seen, float now, float delta) noexcept
    {
        if (!std::isfinite(desired) || !std::isfinite(delta) || delta <= 0.f || !std::isfinite(now) || now < 0.f)
            return started < 0.f;
        if (now < updated || now - updated > .25f)
            *this = {};
        updated = now;
        if (started < 0.f && std::abs(Arc(before[2], desired)) > 65.f)
            started = now;

        // Native aim accelerates with the full angle still to turn. Keep its smaller tracking
        // adjustments, ease into a reversal and let the eyes lead the torso and feet.
        constexpr Angles Rates = { 205.f, 245.f, 300.f, 170.f };
        const float step = std::min(delta, .1f);
        const float scale = started < 0.f ? 1.f : std::clamp((now - started + .5f * step) / .16f, 0.f, 1.f);
        for (std::size_t i = 0; i < after.size(); ++i)
        {
            const float distance = Arc(before[i], after[i]);
            const float limit = Rates[i] * step * scale;
            if (std::abs(distance) > limit)
                after[i] = std::remainder(before[i] + std::copysign(limit, distance), 360.f);
        }
        if (started < 0.f)
            return true;

        if (tracking != target)
        {
            steady = -1.f;
            tracking = target;
        }
        if (target < 0 || seen < started || seen > now || std::abs(Arc(after[2], desired)) > 7.f ||
            std::abs(Arc(after[1], desired)) > 18.f || std::abs(Arc(after[0], desired)) > 55.f)
        {
            steady = -1.f;
            return false;
        }
        if (steady < 0.f)
            steady = now;
        if (now - steady < .08f || now - started < .16f)
            return false;
        *this = {};
        return true;
    }
}
