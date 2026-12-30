#pragma once

#include <foundry/host/nv2a/GPU.hpp>

#include <memory>

namespace foundry::host
{
    struct Context;
}

namespace gameplay::material
{
    /// Reconstruct native weapon draws on a dedicated worker. The recording
    /// thread owns all GPU handles and the worker sees only immutable snapshots.
    class WeaponDetail
    {
    public:
        /// @param host Runtime owning the graphics and title memory services.
        explicit WeaponDetail(foundry::host::Context& host) noexcept;

        /// Stop preparation after the scene observer has detached.
        ~WeaponDetail();

        /// @param registers Original texture identity, before any draw overrides.
        /// @param draw Title draw after grip, sight and existing model corrections.
        /// @param spare Whether the fragment program leaves stage two unused.
        void Apply(const foundry::host::nv2a::Kelvin& registers, foundry::host::render::DrawCall& draw, bool spare) noexcept;

    private:
        struct State;                 ///< Cache and thread shared by held and world draws.
        std::unique_ptr<State> state; ///< Empty if the renderer is unavailable.
    };
}
