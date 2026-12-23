#include <gameplay/SightMesh.hpp>

#include "SightStrip.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gameplay
{
    std::uint16_t SightMesh::MountP90(std::byte* vertices, std::span<std::uint16_t> indices) noexcept
    {
        // Follow the profile from the inside of the eyepiece to the front
        // lip. Each bevel has its own normals and samples the rail material.
        SightStrip strip{ vertices, indices, P90Count, Skip };
        constexpr float X = Window[0], Y = Window[1], Z = Window[2];

        struct Rim
        {
            float W;     ///< Half width.
            float H;     ///< Half height.
            float Cut;   ///< Corner chamfer.
            float Depth; ///< Offset from the rear window.
        };

        constexpr Rim Sections[] = {
            { Width, Height, .0012f, 0.f }, { .0107f, .0081f, .0016f, -.0012f }, { .0128f, .0102f, .0025f, -.0012f }, { .0137f, .0111f, .003f, .0003f }, { .0137f, .0111f, .003f, Tunnel }, { .0126f, .010f, .0025f, Tunnel + .001f }, { Width, Height, .0012f, Tunnel }
        };
        const auto corner = [](Rim r, unsigned i) -> SightStrip::Point
        {
            const float w = r.W, h = r.H, a = w - r.Cut, b = h - r.Cut;
            const float x[] = { -w, -w, -a, a, w, w, a, -a };
            const float y[] = { -b, b, h, h, b, -b, -h, -h };
            return { X + x[i], Y + y[i], Z + r.Depth };
        };
        const auto face = [&](unsigned material, SightStrip::Point a, SightStrip::Point b, SightStrip::Point c, SightStrip::Point d)
        {
            const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
            const float x = dy * (c[2] - a[2]) - dz * (c[1] - a[1]);
            const float y = dz * (c[0] - a[0]) - dx * (c[2] - a[2]);
            const float z = dx * (c[1] - a[1]) - dy * (c[0] - a[0]);
            const float scale = 1.f / std::sqrt(x * x + y * y + z * z);
            const auto normal = Normal(x * scale, y * scale) | std::uint32_t(std::lround(511.f * z * scale)) << 22;
            const unsigned first = strip.Next;
            strip.Face(material, normal, { a, b, c, d });
            // Map the housing onto the receiver finish. Use the matte
            // side panel inside the tube so the bevels do not mirror the sky.
            if (material != 3338 && material != 3579)
                return;
            const bool wall = material == 3579;
            const bool end = std::abs(z) > std::max(std::abs(x), std::abs(y));
            const bool top = !end && std::abs(y) > std::abs(x);
            for (unsigned i = first; i < strip.Next; ++i)
            {
                auto* vertex = vertices + i * Stride;
                SightStrip::Point position;
                std::memcpy(position.data(), vertex, sizeof(position));
                const float u = end ? position[0] : position[2] - .025f;
                const float v = top ? position[0] : position[1] - Y;
                const float uv[] = { (wall ? 454.f + 600.f * u : 436.f + 693.f * u) / 512.f,
                                     (wall ? 40.f - 680.f * v : 70.f - 585.f * v) / 256.f - 1.f };
                std::memcpy(vertex + 28, uv, sizeof(uv));
            }
        };
        for (unsigned j = 0; j < std::size(Sections); ++j)
        {
            const auto from = Sections[j], to = Sections[(j + 1) % std::size(Sections)];
            for (unsigned i = 0; i < 8; ++i)
            {
                const unsigned k = (i + 1) % 8;
                face(j == 6 ? 3579 : j == 2 ? 3342
                                            : 3338,
                     corner(from, k), corner(from, i), corner(to, k), corner(to, i));
            }
        }
        // An angled saddle seats the optic on BLACK's raised rail. The
        // low extension at the front houses the daylight collector.
        const auto block = [&](unsigned material, float width, float low, float high, float rear, float front, float left, float right)
        {
            const float l = X - width, r = X + width;
            face(material, { l, low, rear }, { l, high, left }, { r, low, rear }, { r, high, left });
            face(material, { r, low, front }, { r, high, right }, { l, low, front }, { l, high, right });
            face(material, { l, low, front }, { l, high, right }, { l, low, rear }, { l, high, left });
            face(material, { r, low, rear }, { r, high, left }, { r, low, front }, { r, high, right });
            face(material, { l, high, left }, { l, high, right }, { r, high, left }, { r, high, right });
            face(material, { r, low, rear }, { r, low, front }, { l, low, rear }, { l, low, front });
        };
        block(3336, .013f, .123f, .130f, -.039f, .089f, -.039f, .089f);
        block(3338, .0136f, .129f, .1395f, -.038f, .089f, -.009f, .059f);
        block(3338, .0127f, .1295f, .141f, .058f, .088f, .058f, .076f);
        block(3342, .009f, .1408f, .1418f, .060f, .075f, .060f, .075f);
        block(3518, .009f, .1598f, .1608f, -.004f, .054f, -.004f, .054f);

        // Recessed round fastener on the rear foot, with a dark centre.
        constexpr unsigned Sides = 12;
        const unsigned head = strip.Next;
        constexpr float Radius[] = { .005f, .004f, .0022f, .0021f, 0.f };
        constexpr float Half[] = { .0128f, .0145f, .0145f, .0137f, .0137f };
        static_assert(Skip + 4 * (7 * 8 + 5 * 6) + Sides * std::size(Radius) <= First);
        for (unsigned j = 0; j < std::size(Radius); ++j)
        {
            for (unsigned i = 0; i < Sides; ++i)
            {
                const float angle = float(i) * 2.f * std::numbers::pi_v<float> / Sides;
                const float y = std::cos(angle), z = std::sin(angle);
                auto* vertex = vertices + strip.Next * Stride;
                std::memcpy(vertex, vertices + (j < 3 ? 3342 : 3579) * Stride, Stride);
                const float position[] = { X + Half[j], .128f + Radius[j] * y, -.032f + Radius[j] * z };
                const auto normal = j ? Normal(1.f, 0.f) : Normal(0.f, y) | std::uint32_t(std::lround(511.f * z)) << 22;
                std::memcpy(vertex, position, sizeof(position));
                std::memcpy(vertex + 24, &normal, sizeof(normal));
                const unsigned next = head + j * Sides + (i + 1) % Sides;
                if (j)
                    strip.Quad(strip.Next - Sides, next - Sides, strip.Next, next);
                ++strip.Next;
            }
        }
        return static_cast<std::uint16_t>(strip.Length);
    }
}
