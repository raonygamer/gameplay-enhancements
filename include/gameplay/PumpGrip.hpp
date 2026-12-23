#pragma once

#include <runner/render/DrawTypes.hpp>
#include <runner/shader/nv2a/ShaderInterface.hpp>

namespace gameplay
{
    /// Fits the support hand to the SPAS fore-end while it carries the pump.
    class PumpGrip
    {
    public:
        /// Number of indices in either first-person SPAS arm strip.
        static constexpr unsigned Count = 2923;

        /// @param call Arm draw being recorded. Other draws retain the original palette.
        /// @note The replacement data remains owned by the observer until Draw consumes it.
        void Fit(runner::render::DrawCall& call) noexcept;

    private:
        runner::shader::nv2a::VertexConstants skin; ///< Private to this draw on the recording thread.
    };
}
