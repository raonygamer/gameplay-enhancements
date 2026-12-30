#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/FlashProjection.hpp>
#include <gameplay/FlashTarget.hpp>
#include <gameplay/PumpGrip.hpp>
#include <gameplay/RingSight.hpp>
#include <gameplay/WeaponMaterials.hpp>
#include <gameplay/material/WeaponDetail.hpp>

#include <foundry/HookGroup.hpp>
#include <foundry/Mod.hpp>
#include <foundry/game/CodeSite.hpp>

#include <foundry/host/nv2a/GPU.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace gameplay
{
    /// Draws weapon flashes with the depth of the world and the first-person model.
    class GAMEPLAY_API MuzzleFlash final : private foundry::host::nv2a::SceneObserver
    {
    public:
        /// The accepted-shot reset at the end of the first-person flash setup.
        static const foundry::game::CodeSite Start;
        /// Particle selection, billboard setup and immediate draw.
        static const std::array<foundry::game::CodeSite, 7> Sites;

        /// Attached weapon update and end of the world effects draw.
        static const std::array<foundry::game::CodeSite, 2> ActorSites;

        /// @param context Borrowed runner and lifetime hooks for the active mod.
        /// @param actors Whether the host and both attachment sites support world flashes.
        MuzzleFlash(foundry::ModContext& context, bool actors);

        /// @return Whether the observer can draw the P90 lens with the housing.
        bool HasRingSight() const noexcept
        {
            return observing && ringVertex && ringFragment;
        }

        /// @return The weapon material controller sharing this mod's scene observer, when available.
        WeaponMaterials* GetMaterials() noexcept
        {
            return observing && materials ? &*materials : nullptr;
        }

        /// Begins the next player burst.
        /// @return Independent noise seed shared with the model animation.
        std::uint32_t Fire() noexcept;
        /// Retires outstanding markers before the GPU resources and callback are released.
        ~MuzzleFlash();

        MuzzleFlash(const MuzzleFlash&) = delete;
        MuzzleFlash& operator=(const MuzzleFlash&) = delete;

    private:
        /// One attached burst on the title thread. Repeated shots replace the same barrel's fading jet.
        struct Burst
        {
            std::uint32_t Owner;           ///< Weapon address, used as an identity within one frame.
            black::MuzzleTransform Muzzle; ///< Final transform from the attachment update.
            float Size;                    ///< Half extent in weapon units.
            float Start;                   ///< World clock when fired.
            unsigned Stage;                ///< Expansion phase.
            unsigned Alpha;                ///< Opacity of this phase.
            std::uint32_t Seed;            ///< Stable across updates of this effect.
        };

        /// @param context Title hooks, retained by the mod.
        void ObserveActors(foundry::ModContext& context);
        /// @param cpu Registers at the attachment update.
        void Capture(bjit::hook::InstructionContext& cpu);
        /// @param camera Projection before the first-person pass changes it.
        void Project(const black::RenderCamera& camera);

        /// @param registers Camera and sight transform at the P90 draw.
        /// @param call Skinned first-person housing supplying depth and viewport state.
        void CaptureSight(const foundry::host::nv2a::Kelvin& registers, const foundry::host::render::DrawCall& call) noexcept;

        /// @param registers NV2A state at the sprite batch.
        /// @param fragment Fragment combiner description.
        /// @param call Native draw, still readable by lighting observers after colour writes are disabled.
        void SceneDraw(const foundry::host::nv2a::Kelvin& registers, const foundry::host::shader::nv2a::FragmentShaderKey& fragment, foundry::host::render::DrawCall& call) noexcept override;
        /// @param data Visibility marker or projected flash batch.
        /// @return Only draws require a playback pass.
        std::span<const std::byte> RecordMarker(std::span<const std::byte> data) noexcept override;

        /// @param backend Renderer playing this frame.
        /// @param scene Scene about to be reconstructed.
        void BeforeInterface(foundry::host::render::Backend& backend, const foundry::host::render::SceneInfo& scene) override;
        /// @param backend Renderer playing this frame.
        /// @param pass First foreground pass receives the collimated markings.
        void PassBegin(foundry::host::render::Backend& backend, const foundry::host::render::PassInfo& pass) override;

        /// Remembers the depth used to draw the weapon before BLACK composites its effects.
        /// @param backend Renderer playing this frame.
        /// @param pass Just completed attachments.
        void PassEnd(foundry::host::render::Backend& backend, const foundry::host::render::PassInfo& pass) override;

        /// Measures the forward light for both markings of the P90 in a single pixel.
        /// @param backend Renderer playing this frame.
        /// @param pass Completed scene before the first-person flash.
        void CollectLight(foundry::host::render::Backend& backend, const foundry::host::render::PassInfo& pass) const;

        /// Submits the flash against the depth of the same frame and colour target.
        /// @param backend Renderer playing this frame.
        /// @param pass Last pass before the billboard draw, sometimes colour only.
        /// @param data World flash batch, player billboard, vented shot or delayed glass.
        void MarkedPass(foundry::host::render::Backend& backend, const foundry::host::render::PassInfo& pass, std::span<const std::byte> data) override;

        static constexpr std::size_t Capacity = 80;  ///< BLACK's attachment pool at 0x176C27.
        std::array<Burst, Capacity> bursts;          ///< Title-thread attachments for this frame.
        std::array<FlashProjection, Capacity> draws; ///< Title-thread scene batch.
        std::size_t count = 0;                       ///< Live barrels in bursts.
        std::size_t visible = 0;                     ///< Visible projections in draws.
        std::uint32_t frame = 0;                     ///< Title frame owning both arrays.
        bool observing = false;                      ///< Owns a scene observer slot until shutdown.
        std::optional<std::uint32_t> effectsFrame;   ///< Title frame that has already drawn player effects.
        bool waitForFlash = false;                   ///< Early weapon list requested glass after the player's billboard.

        /// One player draw with the glass composited last, in the same pass.
        struct SightShot
        {
            FlashProjection Flash; ///< Player billboard drawn behind the pane.
            RingSight Projection;  ///< Recorded bone projection, copied with the flash.
        };

        /// Playback copy of markings that must stay out of scene motion and history.
        struct Markings
        {
            RingSight Lens;                             ///< Unjittered projection of the physical window.
            std::uint64_t Frame;                        ///< Frame in which the glass was drawn.
            foundry::host::render::TargetHandle Source; ///< Scene containing the glass.
            bool Ready = false;                         ///< Interface transition observed for this source.
        };

        std::optional<Markings> markings;                      ///< One-frame playback state, independent of the recording thread.
        SightShot sight;                                       ///< Projection from the housing draw on the recording thread.
        std::optional<std::uint64_t> sightFrame;               ///< Frame awaiting the end of the viewmodel list.
        std::optional<std::uint64_t> replacing;                ///< Recording thread only. Frame currently drawing replacement effects.
        std::optional<WeaponMaterials> materials;              ///< Applied alongside the hand pose before capture.
        std::optional<material::WeaponDetail> detail;          ///< Native hand and rigid weapon refinement.
        foundry::host::Context& host;                          ///< Services borrowed until mod shutdown.
        foundry::host::render::ShaderHandle vertex;            ///< Projects the local plane.
        foundry::host::render::ShaderHandle fragment;          ///< Evaluates emission and cooling smoke.
        foundry::host::render::ShaderHandle gapVertex;         ///< Projects the local opening and any rim strips.
        foundry::host::render::ShaderHandle gapFragment;       ///< Venting gas and reflected light.
        foundry::host::render::ShaderHandle ringVertex;        ///< Projects the lens with the P90.
        foundry::host::render::ShaderHandle ringFragment;      ///< Collimated reticle and glass.
        foundry::host::render::ShaderHandle collectorVertex;   ///< Covers the single light sample.
        foundry::host::render::ShaderHandle collectorFragment; ///< Forward illumination of the P90 sight.
        foundry::host::render::TargetHandle collector;         ///< Shared by all fragments of this frame's lens.
        float fired = 0;                                       ///< First-person shot time on the simulation clock.
        foundry::host::render::TextureHandle noise;            ///< Immutable four-channel noise tile shared by every shot.
        FlashTarget surface;                                   ///< Matches the weapon and flash on the playback thread.
        PumpGrip grip;                                         ///< SPAS hand palette for the current draw.
        std::uint32_t seed = 0;                                ///< Advanced only when BLACK accepts a flash.
    };
}
