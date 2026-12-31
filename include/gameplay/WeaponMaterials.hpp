#pragma once

#include <gameplay/Export.hpp>

#include <runner/package/Path.hpp>

#include <gameplay/GlockMesh.hpp>

#include <foundry/host/render/Renderer.hpp>
#include <foundry/host/shader/nv2a/FragmentShaderTranslator.hpp>

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>

namespace gameplay
{
    /// Mission-wide preference. Only weapons with an authored replacement override the game's standard set.
    enum class WeaponFinish : std::uint8_t
    {
        Standard, ///< Dark slide.
        Silver,   ///< Earned silver set.
        None,     ///< No mission loaded.
    };

    /// Supplies the first-person mesh and matching maps together, before scene capture.
    class GAMEPLAY_API WeaponMaterials
    {
    public:
        /// @param renderer Recording service owned by the runner.
        /// @param directory Package directory containing the authored assets.
        WeaponMaterials(foundry::host::render::Renderer& renderer, const runner::package::Path& directory);
        /// Joins the reader and retires recorded resources after the scene observer has detached.
        ~WeaponMaterials();

        /// @param finish Choice at mission load. Equal choices reuse the uploaded textures.
        void Select(WeaponFinish finish) noexcept;
        /// @param draw Borrowed scene geometry before motion and lighting capture.
        /// @param key Original fragment program for the equipped model.
        /// @note Only called for candidate strips on the recording thread.
        void Apply(foundry::host::render::DrawCall& draw, const foundry::host::shader::nv2a::FragmentShaderKey& key) noexcept;

    private:
        /// Staged mip levels for one finish. The second image holds tangent slopes and roughness.
        struct Maps
        {
            WeaponFinish Finish;                          ///< Mission choice that requested these maps.
            std::array<std::vector<std::byte>, 2> Images; ///< BC3 chains or decoded BGRA8 levels.
        };

        /// @param directory Texture directory, retained by the reader.
        void Load(const runner::package::Path& directory) noexcept;
        /// @param maps Complete colour and surface chains.
        /// @return Whether both images can be bound.
        bool Upload(const Maps& maps);

        foundry::host::render::Renderer& renderer;                         ///< Outlives recorded submissions.
        foundry::host::render::ShaderHandle silver;                        ///< Energy split for the native silver sphere pass.
        const bool compressed;                                             ///< Native BC3 uploads when supported.
        GlockMesh mesh;                                                    ///< Published once with the first valid pair of maps.
        foundry::host::render::BufferHandle vertices;                      ///< Persistent geometry, with a span fallback.
        std::array<foundry::host::render::TextureHandle, 2> textures = {}; ///< Recorded images for the active finish.
        std::atomic<WeaponFinish> active = WeaponFinish::None;             ///< Resident finish on the recording thread.
        std::atomic<WeaponFinish> requested = WeaponFinish::None;          ///< Desired finish, also wakes the reader.
        std::mutex staging;                                                ///< Protects the handoff, never held across file reads or GPU uploads.
        std::unique_ptr<Maps> staged;                                      ///< One pending upload shared with the reader.
        std::jthread reader;                                               ///< Reads and expands assets off the title and recording threads.
    };
}
