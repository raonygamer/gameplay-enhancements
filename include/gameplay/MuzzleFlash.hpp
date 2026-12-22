#pragma once

#include <foundry/Mod.hpp>
#include <foundry/game/CodeSite.hpp>

#include <runner/render/PassObserver.hpp>

#include <array>
#include <cstdint>
#include <span>

namespace gameplay
{
    /// Draws the player's flash at BLACK's first-person billboard draw, before the HUD.
    class MuzzleFlash final : private runner::render::PassObserver
    {
    public:
        /// The accepted-shot reset, particle selection, billboard setup and immediate draw.
        static const std::array<foundry::game::CodeSite, 8> Sites;

        /// @param context Borrowed runner and lifetime hooks for the active mod.
        explicit MuzzleFlash(foundry::ModContext& context);
        /// Retires outstanding markers before the GPU resources and callback are released.
        ~MuzzleFlash();

        MuzzleFlash(const MuzzleFlash&) = delete;
        MuzzleFlash& operator=(const MuzzleFlash&) = delete;

    private:
        /// Submits the draw using only the snapshot carried with the marker.
        /// @param backend Renderer playing this frame.
        /// @param pass Attachments used by the weapon.
        /// @param data One FlashProjection from the title thread.
        void MarkedPass(runner::render::Backend& backend, const runner::render::PassInfo& pass, std::span<const std::byte> data) override;

        runner::Context& host;                 ///< Services borrowed until mod shutdown.
        runner::render::ShaderHandle vertex;   ///< Projects the local plane.
        runner::render::ShaderHandle fragment; ///< Evaluates emission and cooling smoke.
        runner::render::TextureHandle noise;   ///< Immutable four-channel noise tile shared by every shot.
        std::uint32_t seed = 0;                ///< Advanced only when BLACK accepts a flash.
    };
}
