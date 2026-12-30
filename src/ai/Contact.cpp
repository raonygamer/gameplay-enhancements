#include <gameplay/ai/Contact.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay::ai
{
    namespace
    {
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

    void Contact::See(Actor target, const black::Vector3& point, float now, HabitRecord* reports, float height, bool moving) noexcept
    {
        if (target.ID < 0 || !std::isfinite(now) || now < 0.f || !std::ranges::all_of(point, [](float n)
        {
            return std::isfinite(n);
        }))
            return;
        if (actor != target || now < seen)
        {
            *this = {};
            actor = target;
        }

        // A momentary loss of vision breaks the current trail. A previous lesson can shorten the
        // next observation, but it cannot replace an observed return, movement or stationary spell.
        const bool continuous = IsVisible(now);
        if (!continuous)
            peek = -1.f;
        // A new angle on a stationary player is evidence for a shot, never for a player peek.
        if (!moving && !shifted && blocked >= 0.f && blocked - seen <= Sight && now - blocked >= .18f && now - seen <= 5.f && IsNear(last, point))
        {
            if (emergence >= 0.f && IsNear(corner, point))
            {
                returned = true;
                if (reports)
                    reports->Report(Habit::Peek, blocked, now);
            }
            if (returned)
                peek = now;
            else if (reports)
            {
                const float credit = reports->GetConfidence(Habit::Peek);
                if (credit > 0.f)
                    peek = now + (1.f - credit);
            }
            corner = point;
            emergence = now;
        }

        const float reach = 8.f * (now - seen) + .5f;
        if (!continuous || Range(last, point) > reach * reach || std::abs(last[1] - point[1]) > 1.5f)
        {
            start = post = point;
            began = since = now;
            route = {};
        }
        else
        {
            if (!IsNear(post, point))
            {
                post = point;
                since = now;
            }
            if (!IsNear(corner, point))
                peek = -1.f;
            Follow(point, now, reports);
        }
        // Only the full, unassisted observation can teach another squad. Never feed a prediction back.
        if (now - since >= 3.f)
        {
            held = true;
            if (reports)
                reports->Report(Habit::Hold, since, now);
        }
        const float credit = reports ? reports->GetConfidence(Habit::Hold) : 0.f;
        watch = held ? 1.5f : 3.f - credit * 1.5f;
        last = point;
        shifted = moving;
        heightSeen = std::isfinite(height) ? height : 1.f;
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

    void Contact::Follow(const black::Vector3& point, float now, HabitRecord* reports) noexcept
    {
        const float distance = Range(start, point);
        if (distance < 3.f * 3.f)
            return;
        const Passage current = { start, point, now };
        for (const auto& prior : passages)
        {
            if (prior.Time < 0.f || now - prior.Time < 1.f || !IsNear(start, prior.From) || !IsNear(point, prior.To))
                continue;
            const float dot = (point[0] - start[0]) * (prior.To[0] - prior.From[0]) + (point[2] - start[2]) * (prior.To[2] - prior.From[2]);
            if (dot >= .8f * std::sqrt(distance * Range(prior.From, prior.To)))
            {
                crossed = true;
                if (reports)
                    reports->Report(Habit::Route, began, now);
                break;
            }
        }
        // Always derive direction from this soldier's uninterrupted three metres of observation.
        const float credit = reports ? reports->GetConfidence(Habit::Route) : 0.f;
        if (crossed || (credit > 0.f && now - began >= 1.5f * (1.f - credit)))
            route = current;
        *std::ranges::min_element(passages, {}, &Passage::Time) = current;
        start = point;
        began = now;
    }

    Habit Contact::GetPattern(float now) const noexcept
    {
        if (seen < 0.f || now < seen || now - seen > Pursuit)
            return Habit::None;
        if (peek >= 0.f && seen >= peek && seen - emergence <= 2.f && IsNear(last, corner) && (returned || IsVisible(now)))
            return Habit::Peek;
        if (!IsVisible(now))
            return Habit::None;
        if (route.Time >= 0.f && seen - route.Time <= Sight && IsNear(last, route.To))
            return Habit::Route;
        if (seen - since >= watch)
            return Habit::Hold;
        return Habit::None;
    }

    black::Vector3 Contact::GetTravel() const noexcept
    {
        return { route.To[0] - route.From[0], 0.f, route.To[2] - route.From[2] };
    }
}
