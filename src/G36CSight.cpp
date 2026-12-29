#include <gameplay/SightMesh.hpp>

#include <gameplay/SightStrip.hpp>

#include <cmath>
#include <cstring>

namespace gameplay
{
    std::uint16_t SightMesh::ShapeG36C(std::byte* vertices, std::span<std::uint16_t> indices) noexcept
    {
        // The two faces of the inclined leaf have offset holes. Centre both
        // rims on the sight line and keep their vertices on the original planes.
        for (unsigned i = 3957; i < 4040; ++i)
        {
            if (i == 3961 || (i > 3981 && i < 4024))
                continue;
            auto* vertex = vertices + i * Stride;
            SightStrip::Point point;
            std::memcpy(point.data(), vertex, sizeof(point));
            const float y = point[1] - (point[2] < -.05865f ? .12284f : .12252f);
            const float scale = .00112f / std::hypot(point[0], y);
            const float height = G36CRear[1] + y * scale;
            point[0] *= scale;
            point[2] += .268f * (height - point[1]);
            point[1] = height;
            std::memcpy(vertex, point.data(), sizeof(point));
        }

        // The hood has no blade. Skin the post to the foot of the hood.
        constexpr float L = G36CFront[0] - .00066f, R = G36CFront[0] + .00066f;
        constexpr float B = .1143f, T = G36CFront[1];
        constexpr float N = G36CFront[2], F = N + .003f;
        SightStrip strip{ vertices, indices, G36CCount, First - 20 };
        strip.Face(4564, 513u << 22, { { { L, B, N }, { L, T, N }, { R, B, N }, { R, T, N } } });
        strip.Face(4564, 511u << 22, { { { R, B, F }, { R, T, F }, { L, B, F }, { L, T, F } } });
        strip.Face(4564, Normal(-1.f, 0.f), { { { L, B, F }, { L, T, F }, { L, B, N }, { L, T, N } } });
        strip.Face(4564, Normal(1.f, 0.f), { { { R, B, N }, { R, T, N }, { R, B, F }, { R, T, F } } });
        strip.Face(4564, Normal(0.f, 1.f), { { { L, T, N }, { L, T, F }, { R, T, N }, { R, T, F } } });
        return static_cast<std::uint16_t>(strip.Length);
    }
}
