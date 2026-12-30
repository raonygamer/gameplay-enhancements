#pragma once

#include <gameplay/Export.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace gameplay::material
{
    /// One colour or surface sample in renderer byte order.
    struct Pixel
    {
        std::uint8_t B; ///< Blue or roughness.
        std::uint8_t G; ///< Green or tangent Y.
        std::uint8_t R; ///< Red or occlusion.
        std::uint8_t A; ///< Reflectivity or tangent X.
    };

    /// Encodes four rows at a time so a full-size uncompressed pair is never needed.
    class GAMEPLAY_API Blocks
    {
    public:
        /// @param pixels Four consecutive BGRA rows of a single mip level.
        /// @param output One BC3 block for each four columns of input.
        /// @return Whether the dimensions were valid and every block was written.
        static bool Encode(std::span<const Pixel> pixels, std::span<std::byte> output) noexcept;
    };
}
