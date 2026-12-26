#pragma once

#include <foundry/host/render/PassObserver.hpp>

#include <optional>

namespace gameplay
{
    /// Matches the flash with the depth of the first-person model on the playback thread.
    /// @note BLACK can composite glow without depth between the model and the draw at 0xD4B09.
    class FlashTarget
    {
    public:
        /// Keeps the most recent back buffer with depth across intervening effects.
        /// @param pass Completed title pass.
        void Observe(const foundry::host::render::PassInfo& pass)
        {
            if (pass.BackBuffer && pass.Depth)
                scene = pass;
        }

        /// @param pass Last pass before the flash marker.
        /// @return The matching colour and depth without a material output, or none if the weapon cannot mask the flash.
        std::optional<foundry::host::render::PassInfo> Resolve(const foundry::host::render::PassInfo& pass) const
        {
            if (!pass.BackBuffer || !pass.Color || !pass.Size.Width || !pass.Size.Height || !scene.Depth ||
                scene.Frame != pass.Frame || scene.Color != pass.Color || scene.Size != pass.Size)
                return std::nullopt;
            auto target = scene;
            target.Index = pass.Index;
            target.Material = {};
            return target;
        }

    private:
        foundry::host::render::PassInfo scene = {}; ///< Borrowed attachments and sample offset for this frame.
    };
}
