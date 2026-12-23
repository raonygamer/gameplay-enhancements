#pragma once

#include <runner/shader/nv2a/ShaderInterface.hpp>

namespace gameplay
{
    /// Finite viewing window and collimated markings on the P90.
    struct RingSight
    {
        /// Four-component row of BLACK's vertex program.
        using Vector = runner::shader::nv2a::Vec4;
        Vector Center; ///< Rear window in clip space.
        Vector Right;  ///< Horizontal half extent in clip space.
        Vector Up;     ///< Vertical half extent in clip space.
        Vector View;   ///< Eye to window in sight coordinates and collector illumination.
        Vector Lens;   ///< Half extents and tunnel length in metres, then whether glow has run.

        /// @param constants The same camera and bone rows consumed by the housing draw.
        /// @return Whether the rear glass faces the eye and can reach the viewport.
        bool Project(const std::array<Vector, runner::shader::nv2a::ConstantRegisters>& constants) noexcept;
    };

    static_assert(sizeof(RingSight) == 5 * 16);
}
