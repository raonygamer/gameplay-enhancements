#include <gameplay/ai/Contact.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay::ai
{
    namespace
    {
        /// Allow for BLACK's round-robin sight checks at different frame rates.
        constexpr float Sight = 1.1f;
        /// Long enough for a return, short enough to change tactics by breaking contact.
        constexpr float Memory = 12.f;

        /// @param a First point.
        /// @param b Second point.
        /// @return Squared horizontal distance.
        float Range(const black::Vector3& a, const black::Vector3& b) noexcept
        {
            const float x = a[0] - b[0];
            const float z = a[2] - b[2];
            return x * x + z * z;
        }

        /// @param a First sighting.
        /// @param b Second sighting.
        /// @return Whether the same small area of the same floor was used.
        bool IsNear(const black::Vector3& a, const black::Vector3& b) noexcept
        {
            return Range(a, b) <= 1.6f * 1.6f && std::abs(a[1] - b[1]) < 1.2f;
        }
    }

    void Contact::See(Actor target, const black::Vector3& point, float now) noexcept
    {
        if (target.ID < 0 || !std::isfinite(now) || now < 0.f || !std::ranges::all_of(point, [](float n)
        {
            return std::isfinite(n);
        }))
            return;
        if (actor != target || now < seen || now - seen > Memory)
        {
            *this = {};
            actor = target;
        }
        if (blocked >= 0.f && blocked - seen <= Sight && now - blocked >= .18f && now - seen <= 5.f && IsNear(last, point))
        {
            repeated = emergence >= 0.f && now - emergence <= Memory && IsNear(corner, point);
            corner = point;
            emergence = now;
        }

        // A gap, a wall or an implausible jump breaks the continuous evidence. Keep older completed passes.
        const float reach = 8.f * (now - seen) + .5f;
        if (!IsVisible(now) || Range(last, point) > reach * reach || std::abs(last[1] - point[1]) > 1.5f)
        {
            start = post = point;
            since = now;
        }
        else
        {
            if (!IsNear(post, point))
            {
                post = point;
                since = now;
            }
            Follow(point, now);
        }
        last = point;
        seen = now;
        blocked = -1.f;
    }

    void Contact::Block(float now) noexcept
    {
        if (IsVisible(now))
            blocked = now;
    }

    bool Contact::IsVisible(float now) const noexcept
    {
        return seen >= 0.f && blocked < 0.f && now >= seen && now - seen <= Sight;
    }

    void Contact::Follow(const black::Vector3& point, float now) noexcept
    {
        const float distance = Range(start, point);
        if (distance < 3.f * 3.f)
            return;
        const Passage current = { start, point, now };
        for (const auto& prior : passages)
        {
            if (prior.Time < 0.f || now - prior.Time > Memory || now - prior.Time < 1.f ||
                !IsNear(start, prior.From) || !IsNear(point, prior.To))
                continue;
            const float dot = (point[0] - start[0]) * (prior.To[0] - prior.From[0]) + (point[2] - start[2]) * (prior.To[2] - prior.From[2]);
            if (dot >= .8f * std::sqrt(distance * Range(prior.From, prior.To)))
            {
                route = current;
                break;
            }
        }
        *std::ranges::min_element(passages, {}, &Passage::Time) = current;
        start = point;
    }

    Habit Contact::GetPattern(float now) const noexcept
    {
        if (seen < 0.f || now < seen || now - seen > Pursuit)
            return Habit::None;
        if (repeated && now - emergence <= Memory && IsNear(last, corner))
            return Habit::Peek;
        if (!IsVisible(now))
            return Habit::None;
        if (route.Time >= 0.f && now - route.Time <= Memory && (IsNear(last, route.To) || IsNear(last, route.From)))
            return Habit::Route;
        if (seen - since >= 3.f)
            return Habit::Hold;
        return Habit::None;
    }

    black::Vector3 Contact::GetTravel() const noexcept
    {
        return { route.To[0] - route.From[0], 0.f, route.To[2] - route.From[2] };
    }
}
