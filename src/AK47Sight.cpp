#include <gameplay/SightMesh.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

namespace gameplay
{
    std::uint16_t SightMesh::ShapeAK47(std::byte* vertices, std::span<std::uint16_t> indices) noexcept
    {
        // The old V and tapered post are separate runs joined by duplicate
        // endpoints. Keep the rest of the strip, including the post guards.
        const auto remove = [&](unsigned begin, unsigned end)
        {
            std::fill(indices.begin() + begin, indices.begin() + end, indices[begin - 1]);
        };
        remove(3136, 3148);
        remove(3160, 3169);
        remove(3248, 3254);
        remove(4145, 4162);
        remove(4173, 4178);

        // Two upper corners and a semicircle. Give the face and the cut
        // independent normals on each side of the leaf.
        constexpr unsigned Segments = 12;
        constexpr unsigned Rim = Segments + 3;
        constexpr unsigned Blade = First - 20;
        constexpr unsigned Start = Blade - 4 * Rim;
        static_assert(Start >= Skip);
        static_assert((AKCount + 2 * (2 * Rim + 4) + 2 * Rim + 2 + 5 * 6) * sizeof(std::uint16_t) <= Skip * Stride);
        const auto vertex = [vertices](unsigned index)
        {
            return vertices + index * Stride;
        };
        const auto copy = [&](unsigned dest, unsigned source, const std::array<float, 3>& point)
        {
            std::memcpy(vertex(dest), vertex(source), Stride);
            std::memcpy(vertex(dest), point.data(), 3 * sizeof(float));
        };
        const auto shade = [&](unsigned index, std::uint32_t normal)
        {
            std::memcpy(vertex(index) + 24, &normal, sizeof(normal));
        };

        // Join pairs to the previous strip without changing its winding.
        unsigned length = AKCount;
        const auto pair = [&](unsigned a, unsigned b)
        {
            indices[length++] = static_cast<std::uint16_t>(a);
            indices[length++] = static_cast<std::uint16_t>(b);
        };
        const auto begin = [&](unsigned first)
        {
            pair(indices[length - 1], first);
        };

        constexpr float Radius = .001033f;
        constexpr float Floor = .10020f;
        for (unsigned i = 0; i < Rim; ++i)
        {
            const float angle = std::numbers::pi_v<float> * (std::clamp(i, 1u, Segments + 1) - 1) / Segments;
            const float x = std::cos(angle), y = std::sin(angle);
            for (unsigned side = 0; side < 2; ++side)
            {
                const unsigned face = Start + side * Rim + i;
                const unsigned wall = face + 2 * Rim;
                const float top = side ? .101465f : AKRear[1];
                const float height = i == 0 || i == Rim - 1 ? top : Floor + Radius * (1.f - y);
                const float z = side ? .153591f + .0524f * (height - top) : AKRear[2] + .0834f * (top - height);
                const std::array<float, 3> point = { AKRear[0] - Radius * x, height, z };
                // Share the exact edge with the retained top surfaces.
                if (i == 0 || i == Rim - 1)
                {
                    const unsigned corner = side ? 3650 : 3641;
                    std::memcpy(vertex(i == 0 ? corner : corner - 2), point.data(), 3 * sizeof(float));
                }
                copy(face, side ? 3653 : 3644, point);
                copy(wall, side ? 3652 : 3643, point);
                shade(wall, Normal(x, y));
            }
        }

        // Fan each half of the curved edge out to its lower corner.
        for (unsigned side = 0; side < 2; ++side)
        {
            const unsigned left = side ? 3634 : 3618;
            const unsigned right = side ? 3632 : 3628;
            begin(left);
            for (unsigned i = 0; i < Rim; ++i)
            {
                unsigned corner = side ? 3167 : 3613;
                if (i == 0)
                    corner = left;
                else if (i > Rim / 2)
                    corner = side ? 3171 : 3621;
                pair(corner, Start + (side ? 2 * Rim - 1 - i : i));
            }
            pair(right, right);
        }
        begin(Start + 2 * Rim);
        for (unsigned i = 0; i < Rim; ++i)
            pair(Start + 2 * Rim + i, Start + 3 * Rim + i);

        // The original triangular post disappears at the tip. Keep its top
        // centre and both depths, with a flat cap and parallel sides.
        constexpr float HalfWidth = .00080f;
        const auto blade = [&](unsigned index, unsigned source, float x, float y, float z)
        {
            copy(Blade + index, source, { AKFront[0] + x, y, z });
        };
        constexpr float Bottom = .097101f, Top = AKFront[1], Near = AKFront[2], Far = .565959f;
        for (unsigned side = 0; side < 2; ++side)
        {
            const float x = side ? HalfWidth : -HalfWidth;
            const float z = side ? Far : Near;
            const unsigned cap = 4 * side;
            blade(cap, side ? 3039 : 3046, -HalfWidth, Bottom, z);
            // Use the base metal all the way up the new face. The original
            // tip samples a bright line that splits the post at full zoom.
            blade(cap + 1, side ? 3039 : 3046, -HalfWidth, Top, z);
            blade(cap + 2, side ? 3040 : 3047, HalfWidth, Bottom, z);
            blade(cap + 3, side ? 3040 : 3047, HalfWidth, Top, z);

            const unsigned edge = cap + 8;
            blade(edge, 3045, x, Bottom, Near);
            blade(edge + 1, 3042, x, Top, Near);
            blade(edge + 2, 3038, x, Bottom, Far);
            blade(edge + 3, 3035, x, Top, Far);
            for (unsigned j = 0; j < 4; ++j)
                shade(Blade + edge + j, Normal(side ? 1.f : -1.f, 0.f));
            blade(16 + 2 * side, 3042, x, Top, Near);
            blade(17 + 2 * side, 3035, x, Top, Far);
        }
        for (unsigned i = 16; i < 20; ++i)
            shade(Blade + i, Normal(0.f, 1.f));
        const auto quad = [&](unsigned a, unsigned b, unsigned c, unsigned d)
        {
            begin(Blade + a);
            pair(Blade + a, Blade + b);
            pair(Blade + c, Blade + d);
        };
        quad(0, 1, 2, 3);
        quad(5, 4, 7, 6);
        quad(9, 8, 11, 10);
        quad(12, 13, 14, 15);
        quad(16, 17, 18, 19);
        return static_cast<std::uint16_t>(length);
    }
}
