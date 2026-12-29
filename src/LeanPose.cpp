#include <gameplay/LeanPose.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay
{
    void LeanPose::Step(float direction, float delta) noexcept
    {
        if (direction == 0.f && Amount == 0.f && !probed)
            return;
        const float travel = std::max(0.f, delta) * (direction == 0.f ? 7.5f : 5.5f);
        Amount += std::clamp(direction - Amount, -travel, travel);
        if (Amount == 0.f)
        {
            probed = false;
            aligned = false;
        }
    }

    bool LeanPose::IsFacingCover(const black::CameraMatrix& view) const noexcept
    {
        const auto& side = view.Right.Direction;
        return !aligned || side[0] * tangent[0] + side[2] * tangent[2] < 0.f;
    }

    bool LeanPose::NeedsWall(const black::CameraMatrix& view) const noexcept
    {
        const auto& eye = view.Position.Direction;
        const float x = eye[0] - anchor[0];
        const float y = eye[1] - anchor[1];
        const float z = eye[2] - anchor[2];
        return !probed || x * x + y * y + z * z > .04f;
    }

    void LeanPose::Align(const black::CameraMatrix& view, const black::Vector3& normal) noexcept
    {
        anchor = view.Position.Direction;
        probed = true;
        aligned = false;
        // BLACK's local X points left. Pick the wall tangent closest to screen right.
        const auto& side = view.Right.Direction;
        const float agreement = side[2] * normal[0] - side[0] * normal[2];
        const float length = normal[0] * normal[0] + normal[2] * normal[2];
        if (length < .8f || std::abs(agreement) < .5f)
            return;
        const float scale = std::copysign(1.f / std::sqrt(length), agreement);
        tangent = { normal[2] * scale, 0.f, -normal[0] * scale };
        aligned = true;
    }

    black::Vector3 LeanPose::Sweep(const black::CameraMatrix& view) const noexcept
    {
        const auto& side = view.Right.Direction;
        const float distance = std::copysign(std::abs(Amount) * Reach + Margin, Amount);
        return { distance * (aligned ? tangent[0] : -side[0]), -std::abs(distance) * .14f, distance * (aligned ? tangent[2] : -side[2]) };
    }

    void LeanPose::Apply(black::CameraMatrix& view, const black::Vector3& sweep, float fraction) noexcept
    {
        const float requested = std::abs(Amount) * Reach + Margin;
        const float distance = std::max(0.f, requested * std::min(fraction, 1.f) - Margin);
        Amount = std::copysign(distance / Reach, Amount);
        const float scale = distance / requested;
        const float cosine = std::cos(.15f * Amount);
        const float sine = std::sin(.15f * Amount);
        // Roll the right and up axes together. Forward and the fourth words stay as BLACK wrote them.
        for (std::size_t i = 0; i < sweep.size(); ++i)
        {
            view.Position.Direction[i] += sweep[i] * scale;
            const float x = view.Right.Direction[i];
            const float y = view.Up.Direction[i];
            view.Right.Direction[i] = cosine * x + sine * y;
            view.Up.Direction[i] = cosine * y - sine * x;
        }
    }
}
