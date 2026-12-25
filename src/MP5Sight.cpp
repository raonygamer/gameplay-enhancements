#include <gameplay/SightMesh.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <numbers>

namespace gameplay
{
    namespace
    {
        /// Subdivisions per original edge.
        constexpr unsigned Divisions = 4;
        /// Vertex indices around each lip, clockwise from the top as seen by the player.
        constexpr std::uint16_t Lips[2][10] = {
            { 4472, 4539, 4541, 4545, 4543, 4475, 4480, 4482, 4478, 4473 },
            { 4485, 4547, 4549, 4553, 4551, 4486, 4492, 4494, 4490, 4488 }
        };
        /// Number of vertices around each new lip.
        constexpr unsigned Steps = Divisions * std::size(Lips[0]);

        /// @param i Clockwise step around the new circle.
        /// @return Nearest original corner, wrapping at the top.
        constexpr unsigned Corner(unsigned i) noexcept
        {
            return (i + Divisions / 2) / Divisions % std::size(Lips[0]);
        }
    }

    std::uint16_t SightMesh::RoundMP5(std::byte* vertices, std::span<std::uint16_t> stripData) noexcept
    {
        constexpr unsigned Begin = First - 4 * Steps;
        constexpr std::uint16_t Length = MP5Count + 3 * (2 * Steps + 4);
        static_assert(Length * sizeof(std::uint16_t) <= Skip * Stride && Skip <= Begin);
        // Remove the old inner wall between its duplicate strip endpoints.
        std::fill(stripData.begin() + 3780, stripData.begin() + 3807, stripData[3779]);
        auto* indices = stripData.data() + MP5Count;
        constexpr auto& Centre = MP5Rear;
        constexpr float Radius = .00145f;
        const auto vertex = [vertices](unsigned index)
        {
            return vertices + index * Stride;
        };
        // The drum tilts, so the two original holes are offset. Cut concentric
        // lips with separate surface and wall normals. Keep the outer silhouette.
        for (unsigned i = 0; i < Steps; ++i)
        {
            const float angle = 2.f * std::numbers::pi_v<float> * i / Steps;
            const float x = std::sin(angle), y = std::cos(angle);
            const auto normal = Normal(-x, -y);
            for (unsigned side = 0; side < 2; ++side)
            {
                const auto& lip = Lips[side];
                auto* face = vertex(Begin + side * Steps + i);
                auto* wall = vertex(Begin + (side + 2) * Steps + i);
                const auto* source = vertex(lip[Corner(i)]);
                std::memcpy(face, source, Stride);
                const float z = (side ? -.06485f : -.0668f) + Radius * .268f * y;
                const float point[] = { Centre[0] + Radius * x, Centre[1] + Radius * y, z };
                std::memcpy(face, point, sizeof(point));
                std::memcpy(wall, face, Stride);
                std::memcpy(wall + 24, &normal, sizeof(normal));
                if (i % Divisions == 0)
                {
                    // Circumscribe the new lip with the existing ten corners.
                    constexpr float Surround = .00162f;
                    const float corner[] = { Centre[0] + Surround * x, Centre[1] + Surround * y, z };
                    std::memcpy(vertex(lip[Corner(i)]), corner, sizeof(corner));
                }
            }
        }

        // Join the front face, back face and inside wall with the original winding.
        const auto strip = [&](auto pair)
        {
            *indices = indices[-1];
            ++indices;
            *indices++ = static_cast<std::uint16_t>(pair(0)[0]);
            for (unsigned i = 0; i <= Steps; ++i)
                for (const auto index : pair(i % Steps))
                    *indices++ = static_cast<std::uint16_t>(index);
        };
        strip([](unsigned i)
        {
            return std::array<unsigned, 2>{ Begin + i, Lips[0][Corner(i)] };
        });
        strip([](unsigned i)
        {
            return std::array<unsigned, 2>{ Lips[1][Corner(i)], Begin + Steps + i };
        });
        strip([](unsigned i)
        {
            return std::array<unsigned, 2>{ Begin + 3 * Steps + i, Begin + 2 * Steps + i };
        });
        return Length;
    }
}
