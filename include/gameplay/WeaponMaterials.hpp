#pragma once

#include <gameplay/Export.hpp>

#include <runner/package/Path.hpp>

#include <gameplay/GlockMesh.hpp>
#include <gameplay/material/GoldLibrary.hpp>

#include <foundry/host/nv2a/TextureCache.hpp>
#include <foundry/host/render/Renderer.hpp>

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
        Gold,     ///< Plated weapon on eligible missions.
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
        /// @param everyone Include the world models of enemies, squad members and pickups on INSANE.
        void Select(WeaponFinish finish, bool everyone) noexcept;
        /// @param model Weapon definition entering the local player's inventory.
        void Equip(std::uint64_t model) noexcept;
        /// @param draw Candidate skinned or world weapon strip.
        /// @param registers Kelvin state for the strip.
        /// @param cache Source of the already resolved texture fingerprint.
        /// @param worldModel Select the low-detail stage geometry.
        /// @param surface Whether the third texture stage is free.
        void ApplyAtlas(foundry::host::render::DrawCall& draw, const foundry::host::nv2a::Kelvin& registers, const foundry::host::nv2a::TextureCache& cache, bool worldModel, bool surface) noexcept;
        /// @param draw Borrowed scene geometry before motion and lighting capture.
        /// @note Only called for candidate strips on the recording thread.
        void Apply(foundry::host::render::DrawCall& draw) noexcept;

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
        const bool compressed;                                             ///< Native BC3 uploads when supported.
        std::atomic<bool> worldGold = false;                               ///< Only INSANE replaces the low-detail world texture.
        material::GoldLibrary gold;                                        ///< Staged player and world finishes for the other weapons.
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
