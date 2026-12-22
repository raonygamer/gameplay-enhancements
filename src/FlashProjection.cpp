#include <gameplay/FlashProjection.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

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

    const VentProjection::Opening* VentProjection::Find(std::uint64_t weapon) noexcept
    {
        // BG1_MGN muzzle relative to Pistol_Root is (0, 53.1, 217.5).
        // Pistol_Magazine ends at 30.43, the frame at 31.20. Centre the
        // sheet between them, on the cylinder axis (0.8, 44.97).
        static constexpr Opening Magnum = { .8f, -8.13f, 186.69f, 34.f, 28.f, true };
        // The AK chamber ends at (.42, 52.17, 122.74) in bind space with
        // an 8.55 mm inner radius. Keep the glow behind that lip, inside
        // the cutout, so the returning bolt covers it.
        static constexpr Opening AK = { 2.6f, 2.2f, 556.f, 6.f, 3.f, false };
        static constexpr Opening G36 = { 10.f, -3.f, 373.f, 11.f, 3.f, false };
        switch (weapon)
        {
        case *black::ResourceKey::Encode("BG1_MGN"):
            return &Magnum;
        case *black::ResourceKey::Encode("BG1_AK1"):
            return &AK;
        case *black::ResourceKey::Encode("BG1_ASR"):
            return &G36;
        default:
            return nullptr;
        }
    }

    VentProjection VentProjection::Project(const Opening& opening, const FlashProjection::Transform& matrix, float angle, float size, float extension, std::array<float, 4> pulse) noexcept
    {
        // USA 0x16B3B3 rolls the billboard about local Z. Undo the roll before
        // shifting from the muzzle to the opening in the rig's local axes.
        const float radians = angle * (std::numbers::pi_v<float> / 180.f);
        const float c = std::cos(radians), s = std::sin(radians);
        const float scale = .001f / (.2f * size);
        VentProjection result = {};
        result.Segments = opening.Cylinder ? 32u : 0u;
        for (unsigned i = 0; i < 4; ++i)
        {
            const auto& row = matrix[i];
            const float right = (row[0] * c - row[1] * s) * scale;
            const float up = (row[0] * s + row[1] * c) * scale;
            const float forward = row[2] * scale;
            result.Origin[i] = row[3] + opening.Right * right + opening.Up * up - (opening.Back + extension * 1000.f) * forward;
            result.Lateral[i] = opening.HalfWidth * (opening.Cylinder ? right : forward);
            result.Vertical[i] = opening.HalfHeight * up;
            result.Axial[i] = -forward;
        }
        result.Pulse = pulse;
        return result;
    }
}
