#pragma once

#include <gameplay/Export.hpp>

#include <foundry/host/render/DrawTypes.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

/// Materials and presentation geometry for weapons in the title.
namespace gameplay::material
{
    /// Subdivide curved metal, grips and sights in bind space. Flat panels, hard edges,
    /// UV islands and independently animated parts keep their original shapes.
    struct GAMEPLAY_API WeaponMesh
    {
        using Direction = std::array<float, 3>;           ///< Model-space normal before packing.
        using Topology = foundry::host::render::Topology; ///< Primitive order used by BLACK.

        std::vector<std::byte> Vertices;    ///< Same vertex layout as the source, including all skin rows.
        std::vector<std::uint16_t> Indices; ///< Same topology and winding as the original draw.

        /// @param word Signed NV2A normal components, packed 11/11/10.
        /// @return Model-space direction.
        static Direction Unpack(std::uint32_t word) noexcept;

        /// @param normal Interpolated normal.
        /// @return Normalized direction in the vertex program's original layout.
        static std::uint32_t Pack(const Direction& normal) noexcept;

        /// @param vertices Complete rebased binding for this draw.
        /// @param indices Draw order as little-endian 16-bit indices.
        /// @param stride Size of one rigid pickup or first-person vertex, in bytes.
        /// @param topology Native weapon strip or independent rigid triangles.
        /// @return A self-contained refined mesh, empty if unchanged or not safely divisible.
        /// @note FirstPersonVertex and PickupVertex are the two layouts used by BLACK's
        ///       weapon batches. Skinned draws can store the index strip in unused vertices.
        static WeaponMesh Refine(std::span<const std::byte> vertices, std::span<const std::byte> indices, std::size_t stride, Topology topology);
    };
}
