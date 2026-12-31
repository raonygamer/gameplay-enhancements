#pragma once

#include <gameplay/Export.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace gameplay::material
{
    /// A weapon atlas reconstructed from the active title texture, without changing
    /// its UV layout, material colours, specular mask or finish selection.
    struct GAMEPLAY_API WeaponSurface
    {
        static constexpr unsigned Scale = 4;         ///< Linear increase in resolution.
        static constexpr unsigned Limit = 512 * 256; ///< Largest source atlas in the weapon set.
        unsigned Width = 0;                          ///< Base level width in texels.
        unsigned Height = 0;                         ///< Base level height in texels.
        unsigned Levels = 0;                         ///< Number of complete levels in both chains.
        bool Compressed = false;                     ///< Whether the surface chain uses native BC3 blocks.
        std::vector<std::byte> Colour;               ///< BGRA8, including the original reflection or opacity mask.
        std::vector<std::byte> Detail;               ///< Normal AG, roughness B. R repeats B in BC3 or retains occlusion in BGRA8.

        /// @param pixels Decoded MG5 low-detail DXT1 atlas with alternating transparent texels.
        /// @param width Original width.
        /// @param height Original height.
        /// @note Recover opaque neighbours before forming any material gradients. This
        ///       stipple is part of the specific BLACK weapon atlas, not generic alpha.
        static void FillStipple(std::vector<std::uint32_t>& pixels, unsigned width, unsigned height);

        /// @param pixels Decoded DXT3 world atlas. Only reflectivity changes.
        /// @param width Original width.
        /// @param height Original height.
        /// @note Resolve the four-texel dither before it reaches the roughness estimate.
        static void ResolveDither(std::span<std::uint32_t> pixels, unsigned width, unsigned height);

        /// @param pixels Top level of a decoded BGRA8 weapon texture.
        /// @param width Source width in texels.
        /// @param height Source height in texels.
        /// @param compressed Whether the host accepts BC3 for the material channels.
        /// @return Matching, filtered mip chains, empty for unsupported sizes.
        /// @note Builds off the recording thread. Dimensions are bounded by the verified
        ///       BG1 atlases, from the 64 by 128 pickups to the 512 by 256 skinned models.
        static WeaponSurface Refine(std::span<const std::uint32_t> pixels, unsigned width, unsigned height, bool compressed);
    };
}
