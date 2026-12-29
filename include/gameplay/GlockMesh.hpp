#pragma once

#include <gameplay/Export.hpp>

#include <runner/package/Path.hpp>

#include <foundry/host/render/DrawTypes.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace gameplay
{
    /// Subdivision instructions for the live first-person Glock. No player or model data is held in the package.
    class GAMEPLAY_API GlockMesh
    {
    public:
        /// @param pixel Decoded BGRA8 world atlas texel.
        /// @param x Column in BG1_GK1_LOD.
        /// @param y Row in BG1_GK1_LOD.
        /// @note Preserve the frame, grip, bore and port. The original luminance carries the stamped detail.
        static void PlateSlide(std::uint32_t& pixel, unsigned x, unsigned y) noexcept;

        /// @note Both BG1_GK1 and BG1_GK5 use the same 4118-index strip after rebasing past 1465 arm vertices.
        static constexpr unsigned OriginalCount = 4118;
        /// Number of corners after joining the four refined rows of every face into a continuous strip.
        static constexpr unsigned StripCount = 92124;
        /// @param file Authored refinement recipe.
        /// @return Whether the UV layout and refined strip are complete and usable.
        bool Read(const runner::package::Path& file);

        /// @param draw Candidate first-person draw.
        /// @return Whether the draw matches the verified strip and has usable refined vertices.
        /// @note On first match, copy the animation rows from the live draw, then reuse the same local geometry.
        bool Prepare(const foundry::host::render::DrawCall& draw) noexcept;

        /// @return Refined vertices valid for the lifetime of this mesh.
        std::span<const std::byte> Vertices() const noexcept
        {
            return std::as_bytes(std::span(vertices));
        }

        /// @return Triangle strip with the same winding as the original draw.
        std::span<const std::byte> Indices() const noexcept
        {
            return std::as_bytes(std::span(indices));
        }

    private:
        /// One corner expressed in quarters of the original triangle, with a displacement in tenths of a micron.
        struct Sample
        {
            std::uint16_t Face;                 ///< Nondegenerate source triangle.
            std::uint16_t Barycentric;          ///< First two weights in base eight.
            std::array<std::int16_t, 3> Offset; ///< Local correction from the welded midpoint passes.
            std::array<std::uint16_t, 2> UV;    ///< Normalized texture coordinates.
        };

        /// @note The two Glock batches declare a 36-byte skinned stream with packed normals at 24 and UVs at 28.
        struct Vertex
        {
            std::array<float, 3> Position;  ///< Metres before skinning.
            std::array<std::byte, 12> Skin; ///< Four weights and four palette rows.
            std::uint32_t Normal;           ///< Signed 11/11/10.
            std::array<float, 2> UV;        ///< Model texture coordinates.
        };

        static_assert(sizeof(Vertex) == 36 && sizeof(Sample) == 14);

        std::vector<Sample> samples;        ///< Interpolation table for unique refined vertices.
        std::vector<Vertex> vertices;       ///< Local model data reused with each new animation palette.
        std::vector<std::uint16_t> indices; ///< Strip of connected subdivided faces.
        std::vector<std::byte> original;    ///< Verified index stream for subsequent draw comparisons.
    };
}
