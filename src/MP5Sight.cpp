#include <gameplay/MP5Sight.hpp>

#include <foundry/black/ResourceKey.hpp>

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
        /// File sizes including the textures that distinguish the two finishes.
        constexpr std::size_t Standard = 0xD201C, Silver = 0xC301C;
        /// First-person skinned vertex size in the MP5 .db files.
        constexpr std::size_t Stride = 36;
        /// Subdivisions per original edge.
        constexpr unsigned Divisions = 4;
        /// Vertex indices around each lip, clockwise from the top as seen by the player.
        constexpr std::uint16_t Lips[2][10] = {
            { 4472, 4539, 4541, 4545, 4543, 4475, 4480, 4482, 4478, 4473 },
            { 4485, 4547, 4549, 4553, 4551, 4486, 4492, 4494, 4490, 4488 }
        };
        /// Number of vertices around each new lip.
        constexpr unsigned Steps = Divisions * std::size(Lips[0]);
        /// First index of the two faces and two edges of the inside wall.
        constexpr unsigned First = 1465 - 4 * Steps;

        /// @param i Clockwise step around the new circle.
        /// @return Nearest original corner, wrapping at the top.
        constexpr unsigned Corner(unsigned i) noexcept
        {
            return (i + Divisions / 2) / Divisions % std::size(Lips[0]);
        }

        /// @param bytes Part of the unrelocated model file.
        /// @return FNV-1a signature of the original data.
        std::uint64_t Fingerprint(std::span<const std::byte> bytes) noexcept
        {
            std::uint64_t hash = 14695981039346656037ULL;
            for (const auto byte : bytes)
                hash = (hash ^ std::to_integer<unsigned>(byte)) * 1099511628211ULL;
            return hash;
        }

        /// @param x Horizontal normal component.
        /// @param y Vertical normal component.
        /// @return Packed inward-facing 11:11:10 normal for the wall of the aperture.
        std::uint32_t Normal(float x, float y) noexcept
        {
            const auto component = [](float value)
            {
                return static_cast<std::uint32_t>(std::lround(value * 1023.f)) & 2047u;
            };
            return component(x) | component(y) << 11;
        }

        /// @param vertices Weapon batch before relocation. The two finishes share the same skin.
        /// @param indices Output strip with room for three extra strips joined by degenerate triangles.
        /// @note The weapon and arms have separate copies of the combined vertices.
        /// The weapon's indices start at 1465, leaving the preceding slots free.
        void RoundAperture(std::byte* vertices, std::uint16_t* indices) noexcept
        {
            constexpr auto& Centre = MP5Sight::Rear;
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
                    auto* face = vertex(First + side * Steps + i);
                    auto* wall = vertex(First + (side + 2) * Steps + i);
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
                return std::array<unsigned, 2>{ First + i, Lips[0][Corner(i)] };
            });
            strip([](unsigned i)
            {
                return std::array<unsigned, 2>{ Lips[1][Corner(i)], First + Steps + i };
            });
            strip([](unsigned i)
            {
                return std::array<unsigned, 2>{ First + 3 * Steps + i, First + 2 * Steps + i };
            });
        }
    }

    bool MP5Sight::MatchesSize(std::size_t size) noexcept
    {
        return size == Standard || size == Silver;
    }

    std::span<std::byte> MP5Sight::Open(std::span<std::byte> package) noexcept
    {
        if (!MatchesSize(package.size()) || reinterpret_cast<std::uintptr_t>(package.data()) % alignof(std::uint16_t))
            return {};
        std::uint64_t key;
        std::memcpy(&key, package.data() + 16, sizeof(key));
        const bool silver = package.size() == Silver;
        if (key != (silver ? *black::ResourceKey::Encode("BG1_MP5") : *black::ResourceKey::Encode("BG1_MP1")))
            return {};

        // USA and EU, levels 04 and 08. Verify the batch, draw, strip and
        // drum vertices before changing any of the file's relative offsets.
        const std::size_t batch = silver ? 0x1312C : 0x23110;
        const std::size_t draw = silver ? 0x13180 : 0x23150;
        const std::size_t start = silver ? 0x4B0B0 : 0x231B0;
        constexpr std::size_t Count = 7042;
        const auto original = package.subspan(start + 0x36810, Count * 2);
        if (Fingerprint(package.subspan(batch, draw + 48 - batch)) != (silver ? 0xDDDAD805AEADBD64ULL : 0x20C28B3115C5B7AFULL) ||
            Fingerprint(original) != 0x4CEA3C3019898B91ULL ||
            Fingerprint(package.subspan(start + 4416 * Stride, 138 * Stride)) != 0x88507257CEEA95E4ULL)
            return {};

        // Put the longer strip ahead of the vertex stream in its unused prefix.
        // Rebase the indices so the two ranges stay disjoint. The arms are separate.
        constexpr unsigned Skip = 1024;
        constexpr std::uint16_t Length = Count + 3 * (2 * Steps + 4);
        static_assert(Length * sizeof(std::uint16_t) <= Skip * Stride && Skip <= First);
        auto* vertices = package.data() + start;
        auto* indices = reinterpret_cast<std::uint16_t*>(vertices);
        std::memcpy(indices, original.data(), original.size());
        // Remove the old inner wall between its duplicate strip endpoints.
        std::fill(indices + 3780, indices + 3807, indices[3779]);
        RoundAperture(vertices, indices + Count);
        for (unsigned i = 0; i < Length; ++i)
            indices[i] -= Skip;
        const auto vertexOffset = static_cast<std::uint32_t>(start + Skip * Stride - batch);
        const auto indexOffset = static_cast<std::uint32_t>(start - draw);
        std::memcpy(package.data() + batch + 4, &vertexOffset, sizeof(vertexOffset));
        std::memcpy(package.data() + draw + 36, &Length, sizeof(Length));
        std::memcpy(package.data() + draw + 40, &indexOffset, sizeof(indexOffset));
        return package.subspan(batch, start + 4554 * Stride - batch);
    }
}
