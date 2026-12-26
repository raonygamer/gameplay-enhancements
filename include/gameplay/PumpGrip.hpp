#pragma once

#include <gameplay/Export.hpp>

#include <foundry/host/render/DrawTypes.hpp>
#include <foundry/host/shader/nv2a/ShaderInterface.hpp>

namespace gameplay
{
    /// Fits the support hand to the SPAS fore-end while it carries the pump.
    class GAMEPLAY_API PumpGrip
    {
    public:
        /// Number of indices in either first-person SPAS arm strip.
        static constexpr unsigned Count = 2923;

        /// @param call Arm draw being recorded. Other draws retain the original palette.
        /// @note The replacement data remains owned by the observer until Draw consumes it.
        void Fit(foundry::host::render::DrawCall& call) noexcept;

    private:
        foundry::host::shader::nv2a::VertexConstants skin; ///< Private to this draw on the recording thread.
    };
}
