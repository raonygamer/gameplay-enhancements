#include <gameplay/FlashProjection.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay
{
    std::optional<FlashProjection> FlashProjection::Project(const Transform& matrix, unsigned stage, unsigned alpha, std::uint32_t seed) noexcept
    {
        const auto& [x, y, z, w] = matrix;
        if (stage >= 3 || !alpha || alpha > 255 || !(w[3] > 0.f && w[2] > 0.f && z[3] >= 0.f && z[3] <= w[3]))
            return std::nullopt;
        const float scale = 1.f / w[3];
        const float width = std::hypot(x[0], x[1]) * scale;
        const float height = std::hypot(y[0], y[1]) * scale;
        const float left = x[3] * scale;
        const float up = y[3] * scale;
        if (!(width > 0.f && height > 0.f && width < 4.f && height < 4.f && std::abs(left) <= 1.f + width && std::abs(up) <= 1.f + height))
            return std::nullopt;

        // Project along local +Z. Magnify the small parallax seen straight down a barrel, but
        // let it collapse to zero naturally when looking through the sights.
        const float forward = 2.8f / (w[3] + w[2]);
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
