#include <gameplay/ai/CornerPeek.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay::ai
{
    namespace
    {
        using black::Vector3;

        /// @param a First world position.
        /// @param b Second world position.
        /// @return Squared separation in metres.
        float Separation(const Vector3& a, const Vector3& b) noexcept
        {
            const float x = a[0] - b[0];
            const float y = a[1] - b[1];
            const float z = a[2] - b[2];
            return x * x + y * y + z * z;
        }

        /// @param eye Unshifted native gaze origin.
        /// @param right Direction of a right lean.
        /// @param last Last visible point, independent of the target's current position.
        /// @return Whether the soldier still faces the threatened side of the wall.
        bool IsFacing(const Vector3& eye, const Vector3& right, const Vector3& last) noexcept
        {
            const float x = last[0] - eye[0];
            const float z = last[2] - eye[2];
            const float distance = x * x + z * z;
            // Looking down positive Z in BLACK, a right lean goes toward negative X.
            const float forward = x * right[2] - z * right[0];
            return distance >= 3.f * 3.f && distance <= 45.f * 45.f && forward > 0.f && forward * forward >= .45f * distance;
        }

        /// @param world Collision probes for this area.
        /// @param from Actual eye or shot origin.
        /// @param last Last point seen.
        /// @return Whether a nearby upright piece of cover blocks this lane.
        bool HasWall(CoverProbe& world, const Vector3& from, const Vector3& last)
        {
            const float length = std::sqrt(Separation(from, last));
            if (!(length > .1f))
                return false;
            const float fraction = std::min(1.f, 1.8f / length);
            Vector3 end;
            for (std::size_t i = 0; i < end.size(); ++i)
                end[i] = from[i] + fraction * (last[i] - from[i]);
            const auto* hit = world.Trace(from, end);
            return hit && std::abs(hit->Normal[1]) < .4f && hit->Normal[0] * hit->Normal[0] + hit->Normal[2] * hit->Normal[2] > .8f &&
                   Separation(from, { hit->Point[0], hit->Point[1], hit->Point[2] }) >= .1f * .1f;
        }
    }

    void CornerPeek::SetEye(const Vector3& source, float now) noexcept
    {
        eye = source;
        sampled = now;
    }

    std::optional<Vector3> CornerPeek::Shift(CoverProbe& world, const Vector3& from, const Vector3& right, float amount)
    {
        if (amount == 0.f)
            return from;
        const auto offset = [&](float distance) -> Vector3
        {
            return { from[0] + right[0] * distance, from[1] - LeanPose::Drop * std::abs(distance), from[2] + right[2] * distance };
        };
        const float reach = amount * LeanPose::Reach;
        if (world.Trace(from, offset(reach + std::copysign(LeanPose::Margin, amount))))
            return {};
        return offset(reach);
    }

    bool CornerPeek::CanSee(CoverProbe& world, const View& view, const Vector3& last, float amount) const
    {
        const auto gaze = Shift(world, eye, view.Right, amount);
        if (!gaze || world.Trace(*gaze, last))
            return false;
        const auto barrel = Shift(world, view.Muzzle, view.Right, amount);
        // A muzzle already poking through a wall must not get a free line from the far side.
        return barrel && !world.Trace(*gaze, *barrel) && !world.Trace(*barrel, last);
    }

    CornerPeek::Decision CornerPeek::Update(const View& view, const Contact& contact, CoverProbe& world, float now, float delta, bool firing)
    {
        Decision result;
        const bool resting = !phase && !side;
        const bool blocked = contact.GetBlocked() >= 0.f;
        if (resting && (now < retry || (blocked ? now - contact.GetBlocked() < .08f : !firing || !contact.IsVisible(now))))
            return result;
        const auto last = contact.GetAim();
        if (sampled < 0.f || now < sampled || now - sampled > Contact::Sight ||
            !(Separation(eye, view.Muzzle) < 1.6f * 1.6f) || !IsFacing(eye, view.Right, last) ||
            (!resting && (contact.GetTarget() != opponent || Separation(eye, anchor) > .2f * .2f)))
        {
            *this = {};
            return { resting, 0.f };
        }

        if (resting)
        {
            retry = now + .3f;
            // A soldier can see over a ledge while its edge still obstructs the gun.
            const auto& origin = blocked ? eye : view.Muzzle;
            if (now - contact.GetTime() > 1.3f || !HasWall(world, origin, last))
                return result;
            // Try the edge nearest the witnessed direction first.
            const float first = std::copysign(1.f, (last[0] - eye[0]) * view.Right[0] + (last[2] - eye[2]) * view.Right[2]);
            // Expose only enough of the upper body to clear the corner. The selected
            // distance stays fixed through the burst, including while withdrawing.
            for (float extension : { .5f, .75f, 1.f })
            {
                if (CanSee(world, view, last, first * extension))
                    side = first;
                else if (CanSee(world, view, last, -first * extension))
                    side = -first;
                else
                    continue;
                reach = extension;
                break;
            }
            if (!side)
                return result;
            result.Started = side;
            opponent = contact.GetTarget();
            entered = now;
            anchor = eye;
        }

        const bool reacquired = contact.IsVisible(now) && contact.GetTime() > entered;
        if (side && (now - entered >= 1.45f || now - contact.GetTime() > Contact::Pursuit || (!reacquired && now - entered > Contact::Sight)))
        {
            side = 0.f;
            retry = now + 1.1f;
        }
        const float stride = std::max(delta, 0.f) * (side ? 4.f : 5.f);
        phase += std::clamp(side - phase, -stride, stride);
        result.CanFire = reacquired && side && phase == side;
        if (firing && result.CanFire && !CanSee(world, view, last, GetAmount()))
        {
            result.CanFire = false;
            side = 0.f;
            retry = now + 1.1f;
        }
        return result;
    }
}
