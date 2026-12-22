#include <gameplay/FlashProjection.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay
{
    FlashProjection::Transform FlashProjection::World(const black::RenderCamera& camera, const black::MuzzleTransform& muzzle, float size) noexcept
    {
        Transform matrix = {};
        if (!(camera.NearPlane > 0.f && camera.FarPlane > camera.NearPlane && size > 0.f))
            return matrix;
        auto& [x, y, z, w] = matrix;
        const float half = .2f * size;
        const auto& translation = camera.Projection[3].Direction;
        x[3] = 2 * translation[0] - translation[2];
        y[3] = translation[2] - 2 * translation[1];
        w[3] = translation[2];
        for (unsigned i = 0; i < 3; ++i)
        {
            const auto& row = camera.Projection[i].Direction;
            const float right = 2 * row[0] - row[2], up = row[2] - 2 * row[1];
            x[0] += right * right;
            y[1] += up * up;
            const float extent = muzzle.Forward[i] * half;
            x[2] += right * extent;
            y[2] += up * extent;
            w[2] += row[2] * extent;
            x[3] += right * muzzle.Position[i];
            y[3] += up * muzzle.Position[i];
            w[3] += row[2] * muzzle.Position[i];
        }
        x[0] = std::sqrt(x[0]) * half;
        y[1] = std::sqrt(y[1]) * half;
        z[3] = (w[3] - camera.NearPlane) * (camera.FarPlane / (camera.FarPlane - camera.NearPlane));
        return matrix;
    }

    std::optional<FlashProjection> FlashProjection::Project(const Transform& matrix, unsigned stage, unsigned alpha, std::uint32_t seed) noexcept
    {
        const auto& [x, y, z, w] = matrix;
        if (stage >= 3 || !alpha || alpha > 255 || !(w[3] > 0.f && w[3] + w[2] > 0.f && z[3] >= 0.f && z[3] <= w[3]))
            return std::nullopt;
        const float scale = 1.f / w[3];
        const float width = std::hypot(x[0], x[1]) * scale;
        const float height = std::hypot(y[0], y[1]) * scale;
        const float left = x[3] * scale;
        const float up = y[3] * scale;
        if (!(width > 0.f && height > 0.f && width < 4.f && height < 4.f && std::abs(left) <= 1.f + width && std::abs(up) <= 1.f + height))
            return std::nullopt;

        // Project the point one local half extent down the bore. The title has
        // already applied weapon scale and zoom to both ends of this segment.
        const float forward = 1.f / (w[3] + w[2]);
        const float dx = (x[2] - left * w[2]) * forward / width;
        const float dy = (y[2] - up * w[2]) * forward / height;
        const float length = std::hypot(dx, dy);
        if (!std::isfinite(length))
            return std::nullopt;
        const float limit = .57f / std::max(.57f, length);
        const auto offset = [seed](unsigned shift)
        {
            return static_cast<float>((seed >> shift) & 1023u) / 1024.f;
        };
        return FlashProjection{
            { left, -up, z[3] * scale, static_cast<float>(alpha) / 255.f },
            { width, height, dx * limit, dy * limit },
            { offset(0), offset(10), offset(20), static_cast<float>(stage) }
        };
    }
}
