#include <gameplay/SniperShot.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace gameplay
{
    namespace
    {
        /// The marks' distances from the player's feet along the ground, in metres.
        constexpr std::array<float, 5> MarkReach = { 5.f, 7.f, 10.f, 14.f, 20.f };
        /// The marks' bearings from the view's horizontal forward, in degrees.
        constexpr std::array<float, 7> MarkBearing = { 0.f, 10.f, -10.f, 20.f, -20.f, 30.f, -30.f };
        /// The shortest horizontal part of a direction that gives a bearing.
        constexpr float Level = 1e-3f;
        /// The shortest segment the distance between segments treats as more than a point.
        constexpr float Degenerate = 1e-12f;

        /// A mark and how it serves.
        struct Choice
        {
            black::Vector3 Mark; ///< Where on the ground.
            float Off;           ///< Its angle from the view's forward, in radians.
            float Gap;           ///< How far its path passes from the body's axis, in metres.
        };

        /// @param a One vector.
        /// @param b The other.
        /// @return The dot product of a and b.
        float Dot(const black::Vector3& a, const black::Vector3& b) noexcept
        {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        }

        /// @param a A point.
        /// @param b The point to take from it.
        /// @return a less b.
        black::Vector3 Subtract(const black::Vector3& a, const black::Vector3& b) noexcept
        {
            return { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
        }

        /// @param a A point.
        /// @param b A direction.
        /// @param scale How far along it.
        /// @return a plus b times scale.
        black::Vector3 AddScaled(const black::Vector3& a, const black::Vector3& b, float scale) noexcept
        {
            return { a[0] + b[0] * scale, a[1] + b[1] * scale, a[2] + b[2] * scale };
        }

        /// @param a A vector.
        /// @return The length of a.
        float Length(const black::Vector3& a) noexcept
        {
            return std::sqrt(Dot(a, a));
        }

        /// @param a One vector.
        /// @param b The other.
        /// @return The angle between a and b, in radians, or zero where either has no length.
        float Angle(const black::Vector3& a, const black::Vector3& b) noexcept
        {
            const float lengths = Length(a) * Length(b);
            if (!(lengths > 0.f))
            {
                return 0.f;
            }
            return std::acos(std::clamp(Dot(a, b) / lengths, -1.f, 1.f));
        }

        /// The least distance between two segments (C. Ericson, Real-Time Collision Detection, 2005, 5.1.9).
        ///
        /// @param start Where one segment starts.
        /// @param end Where it ends.
        /// @param otherStart Where the other starts.
        /// @param otherEnd Where the other ends.
        /// @return The distance between [start, end] and [otherStart, otherEnd].
        float SegmentDistance(const black::Vector3& start, const black::Vector3& end, const black::Vector3& otherStart, const black::Vector3& otherEnd) noexcept
        {
            const black::Vector3 along = Subtract(end, start);
            const black::Vector3 otherAlong = Subtract(otherEnd, otherStart);
            const black::Vector3 between = Subtract(start, otherStart);
            const float a = Dot(along, along);
            const float e = Dot(otherAlong, otherAlong);
            const float f = Dot(otherAlong, between);
            float s = 0.f;
            float t = 0.f;
            if (a <= Degenerate && e <= Degenerate)
            {
                return Length(between);
            }
            if (a <= Degenerate)
            {
                t = std::clamp(f / e, 0.f, 1.f);
            }
            else
            {
                const float c = Dot(along, between);
                if (e <= Degenerate)
                {
                    s = std::clamp(-c / a, 0.f, 1.f);
                }
                else
                {
                    const float b = Dot(along, otherAlong);
                    const float denominator = a * e - b * b;
                    if (denominator > 0.f)
                    {
                        s = std::clamp((b * f - c * e) / denominator, 0.f, 1.f);
                    }
                    t = (b * s + f) / e;
                    if (t < 0.f)
                    {
                        t = 0.f;
                        s = std::clamp(-c / a, 0.f, 1.f);
                    }
                    else if (t > 1.f)
                    {
                        t = 1.f;
                        s = std::clamp((b - c) / a, 0.f, 1.f);
                    }
                }
            }
            return Length(Subtract(AddScaled(start, along, s), AddScaled(otherStart, otherAlong, t)));
        }

        /// @param muzzle Where the shot leaves the rifle.
        /// @param mark Where it is aimed.
        /// @param ground The height of the ground at the player's feet.
        /// @return Where the shot's path past the mark is followed to: Overshoot on, or Sink under the ground.
        black::Vector3 FindPathEnd(const black::Vector3& muzzle, const black::Vector3& mark, float ground) noexcept
        {
            const black::Vector3 toward = Subtract(mark, muzzle);
            const float length = Length(toward);
            if (!(length > 0.f))
            {
                return mark;
            }
            const black::Vector3 direction = { toward[0] / length, toward[1] / length, toward[2] / length };
            float past = SniperShot::Overshoot;
            if (direction[1] < 0.f)
            {
                past = std::min(past, (mark[1] - (ground - SniperShot::Sink)) / -direction[1]);
            }
            return AddScaled(mark, direction, std::max(past, 0.f));
        }
    }

    float SniperShot::FlightStep(const black::Vector4& shooter, const black::Vector4& aim, float speed, float delta) noexcept
    {
        const black::Vector3 path = { aim[0] - shooter[0], aim[1] - shooter[1] - MuzzleHeight, aim[2] - shooter[2] };
        const float distance = Length(path);
        if (!(delta > 0.f && speed > 0.f && std::isfinite(distance)))
            return delta;
        // BLACK tests the shot on the update after the timer expires. Count
        // this step towards flight and let that update do the hit test.
        constexpr float Deadline = .5f;
        const float travel = speed * delta;
        return travel >= distance ? Deadline : Deadline * (travel / distance);
    }

    bool SniperShot::IsLethal(const black::Vector3& shooter, const black::Vector3& target) noexcept
    {
        const black::Vector3 offset = Subtract(shooter, target);
        const float distance = Length(offset);
        return distance >= LethalDistance && offset[1] >= distance * std::sin(LethalElevation);
    }

    black::Vector3 SniperShot::FindMiss(const black::Vector3& muzzle, const black::Vector3& feet, const View& view, float stray) noexcept
    {
        float forwardX = view.Forward[0];
        float forwardZ = view.Forward[2];
        float level = std::hypot(forwardX, forwardZ);
        if (!(level > Level))
        {
            forwardX = muzzle[0] - feet[0];
            forwardZ = muzzle[2] - feet[2];
            level = std::hypot(forwardX, forwardZ);
        }
        if (!(level > Level))
        {
            forwardX = 0.f;
            forwardZ = 1.f;
            level = 1.f;
        }
        forwardX /= level;
        forwardZ /= level;

        const black::Vector3 head = { feet[0], feet[1] + BodyHeight, feet[2] };
        const float clearance = BodyRadius + Margin + std::max(stray, 0.f) * Length(Subtract(muzzle, feet));
        const bool everyWay = view.HalfAngle >= std::numbers::pi_v<float>;
        std::optional<Choice> seen;
        std::optional<Choice> clear;
        std::optional<Choice> farthest;
        for (const float reach : MarkReach)
        {
            for (const float bearing : MarkBearing)
            {
                const float turn = bearing * std::numbers::pi_v<float> / 180.f;
                const float x = forwardX * std::cos(turn) + forwardZ * std::sin(turn);
                const float z = forwardZ * std::cos(turn) - forwardX * std::sin(turn);
                const black::Vector3 mark = { feet[0] + x * reach, feet[1], feet[2] + z * reach };
                const Choice measured = {
                    mark,
                    Angle(view.Forward, Subtract(mark, view.Eye)),
                    SegmentDistance(muzzle, FindPathEnd(muzzle, mark, feet[1]), feet, head),
                };
                const bool keepsClear = measured.Gap >= clearance;
                if (keepsClear && (everyWay || measured.Off <= ViewShare * view.HalfAngle) && (!seen || measured.Off < seen->Off))
                {
                    seen = measured;
                }
                if (keepsClear && (!clear || measured.Off < clear->Off))
                {
                    clear = measured;
                }
                if (!farthest || measured.Gap > farthest->Gap)
                {
                    farthest = measured;
                }
            }
        }
        if (seen)
        {
            return seen->Mark;
        }
        if (clear)
        {
            return clear->Mark;
        }
        return farthest->Mark;
    }
}
