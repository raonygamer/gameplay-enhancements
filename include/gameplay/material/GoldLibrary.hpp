#pragma once

#include <gameplay/Export.hpp>
#include <gameplay/material/GoldMaterial.hpp>

#include <foundry/host/render/Renderer.hpp>
#include <runner/package/Path.hpp>

#include <atomic>
#include <thread>

namespace gameplay::material
{
    /// Holds small world maps, instant hand previews and the three most recent
    /// high-resolution weapons. Only the recording thread touches texture handles.
    class GAMEPLAY_API GoldLibrary
    {
    public:
        /// @param renderer Recording service owned by the runtime.
        /// @param directory Package containing assets/textures/gold.mask.
        GoldLibrary(foundry::host::render::Renderer& renderer, const runner::package::Path& directory);
        /// Stops the worker and retires all images, including incomplete uploads.
        ~GoldLibrary();

        /// Starts preparing the small maps once, when Gold is first selected.
        void Start() noexcept;

        /// @param model BLACK definition being equipped by the local player.
        void Equip(std::uint64_t model) noexcept;

        /// @param draw Candidate strip on the recording thread.
        /// @param fingerprint Original image identity from the resolved texture cache.
        /// @param world Rigid pickup or soldier weapon rather than a skinned held weapon.
        /// @param surface Whether the title leaves texture stage two available for auxiliary data.
        void Apply(foundry::host::render::DrawCall& draw, std::uint64_t fingerprint, bool world, bool surface) noexcept;

    private:
        static constexpr auto Count = GoldMaterial::Weapons.size(); ///< Original weapon layouts.
        static constexpr unsigned Prepare = 1u << Count;            ///< First Gold mission.
        static constexpr unsigned Posted = Prepare << 1;            ///< Worker has released the transfer slot.
        static constexpr unsigned Stop = Posted << 1;               ///< Stop after the current bake.
        static_assert(Count < 29);

        using Texture = foundry::host::render::TextureHandle;
        using Pair = std::array<Texture, 2>;

        /// Both stages belonging to one atlas.
        struct Skin
        {
            GoldMaterial::Maps Preview; ///< Released on first upload.
            Pair Small = {};            ///< Persistent map pair for world and initial hand draws.
            Pair Full = {};             ///< Optional, limited to the most recent held weapons.
            std::uint64_t Last = 0;     ///< Frame of the last held draw.
        };

        /// @param path Authored mask library in the mod package.
        void Load(const runner::package::Path& path) noexcept;
        /// @param index Valid non-Glock weapon.
        void Request(std::size_t index) noexcept;
        /// Advances a partial upload by one image per frame.
        void Advance() noexcept;
        /// @param maps Complete CPU chains.
        /// @param channel Image number, zero for colour and one for the surface.
        /// @return A fully recorded image, or an empty handle if allocation failed.
        Texture Upload(const GoldMaterial::Maps& maps, unsigned channel);
        /// @param pair Handles to release on the recording thread.
        void Release(Pair& pair) noexcept;

        foundry::host::render::Renderer& renderer;         ///< Owned by the runtime until after teardown.
        const GoldMaterial::Detail detail;                 ///< Selected by native BC3 support.
        std::array<std::array<Skin, 2>, Count> skins = {}; ///< First-person and rigid variants.
        std::atomic<bool> ready = false;                   ///< Initial low-resolution batch has been published.
        std::atomic<unsigned> requests = 0;                ///< Pending weapon bits plus the coordination flags.
        std::atomic<unsigned> unavailable = 0;             ///< Failed high-detail donors or allocations. Keep the fallback.
        std::atomic<unsigned> resident = 0;                ///< GPU-resident high-resolution pairs.
        std::atomic<std::size_t> current = Count;          ///< Most recently requested, preferred over preloads.
        std::size_t stagedIndex = Count;                   ///< Producer writes only while Posted is clear.
        GoldMaterial::Maps staged;                         ///< Single worker-to-renderer transfer slot.
        Pair uploading = {};                               ///< Hidden until both images are ready.
        std::uint64_t lastUpload = ~std::uint64_t{};       ///< Last frame that recorded a large transfer.
        std::jthread reader;                               ///< Final member, after all published state.
    };
}
