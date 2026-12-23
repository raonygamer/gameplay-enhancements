#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace gameplay
{
    /// Appends sight faces to a verified skinned triangle strip.
    struct SightStrip
    {
        /// A vertex position in bind space.
        using Point = std::array<float, 3>;
        /// Bytes per skinned vertex.
        static constexpr unsigned Stride = 36;

        std::byte* Vertices;              ///< Weapon batch before rebasing.
        std::span<std::uint16_t> Indices; ///< Strip plus free slots.
        unsigned Length;                  ///< Next index to write.
        unsigned Next;                    ///< Next free vertex.

        /// @param a First corner of the first triangle.
        /// @param b First corner of the diagonal.
        /// @param c Other end of the diagonal.
        /// @param d Final corner.
        void Quad(unsigned a, unsigned b, unsigned c, unsigned d) noexcept
        {
            // Join successive strips with degenerate triangles, retaining winding.
            if (Length & 1u)
            {
                Indices[Length] = Indices[Length - 1];
                ++Length;
            }
            Indices[Length] = Indices[Length - 1];
            ++Length;
            for (unsigned index : { a, a, b, c, d })
                Indices[Length++] = static_cast<std::uint16_t>(index);
        }

        /// @param source Vertex supplying the bone, weights and material.
        /// @param normal Packed 11:11:10 normal.
        /// @param corners Positions in triangle strip order.
        void Face(unsigned source, std::uint32_t normal, const std::array<Point, 4>& corners) noexcept
        {
            Quad(Next, Next + 1, Next + 2, Next + 3);
            for (const auto& point : corners)
            {
                auto* vertex = Vertices + Next++ * Stride;
                std::memcpy(vertex, Vertices + source * Stride, Stride);
                std::memcpy(vertex, point.data(), sizeof(point));
                std::memcpy(vertex + 24, &normal, sizeof(normal));
            }
        }
    };
}
