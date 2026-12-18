#include <gameplay/MachCone.hpp>

#include <cmath>

namespace gameplay
{
    namespace
    {
        /// The nearest a listener may be to the path and still be beside it, in metres: closer, the bullet hit it.
        constexpr float Touching = 0.05f;
    }

    std::optional<MachCone> MachCone::Find(const black::Vector3& origin, const black::Vector3& direction, float length, float speed, const black::Vector3& listener, float soundSpeed) noexcept
    {
        if (!(speed > soundSpeed) || !(soundSpeed > 0.f) || !(length > 0.f))
        {
            return std::nullopt;
        }
        black::Vector3 offset = {};
        float along = 0.f;
        for (int axis = 0; axis < 3; ++axis)
        {
            offset[axis] = listener[axis] - origin[axis];
            along += offset[axis] * direction[axis];
        }
        float squared = 0.f;
        for (int axis = 0; axis < 3; ++axis)
        {
            const float across = offset[axis] - along * direction[axis];
            squared += across * across;
        }
        const float miss = std::sqrt(squared);
        if (!(miss > Touching))
        {
            return std::nullopt;
        }
        const float mach = speed / soundSpeed;
        const float slope = std::sqrt(mach * mach - 1.f); // cot μ
        const float emitted = along - miss / slope;       // r tan μ short of the nearest point
        if (emitted < 0.f || emitted > length)
        {
            return std::nullopt;
        }
        MachCone cone = {};
        for (int axis = 0; axis < 3; ++axis)
        {
            cone.Source[axis] = origin[axis] + direction[axis] * emitted;
        }
        // The cone's normal makes μ with the path's normal, so the crack travels r / cos μ = r M / cot μ.
        cone.Arrival = emitted / speed + miss * mach / (slope * soundSpeed);
        cone.Miss = miss;
        cone.Mach = mach;
        return cone;
    }
}
