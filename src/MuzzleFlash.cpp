#include <gameplay/MuzzleFlash.hpp>

#include <gameplay/FlashProjection.hpp>
#include <gameplay/SightMesh.hpp>

#include <foundry/black/Display.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/ResourceKey.hpp>
#include <foundry/black/Weapon.hpp>

#include <foundry/host/d3d/Direct3D.hpp>
#include <foundry/host/nv2a/GPUThread.hpp>
#include <foundry/host/render/Backend.hpp>
#include <foundry/host/render/Renderer.hpp>

#include <bjit/hook/Manager.hpp>

#include <algorithm>
#include <bit>
#include <cstring>
#include <string_view>
#include <vector>

namespace gameplay
{
    namespace
    {
        using bjit::guest::Register;

        /// Instruction sites verified together before any draws change.
        enum Site : std::size_t
        {
            Caller,        ///< Only caller of the billboard draw.
            Draw,          ///< Immediate triangles.
            Particle,      ///< First-person particle request after the flash starts.
            AfterParticle, ///< End of that request.
            Texture,       ///< Native texture check.
            SelectStage,   ///< Choose this stage's size and opacity.
            Opacity,       ///< Skip zero-alpha textures.
        };

        constexpr std::byte BeginFlashes = std::byte{ 1 }; ///< Start of the world particle list.
        constexpr std::byte Glass = std::byte{ 2 };        ///< Pane without a player billboard.

        /// Layers of the sight on the scene and foreground targets.
        enum class OpticLayer : std::uint32_t
        {
            Complete, ///< Ordinary depth-tested lens.
            Window,   ///< Coating and wear move with the weapon.
            Reticle,  ///< Markings are independent of scenery seen through the glass.
        };

        /// @param definition Weapon selected for the first-person flash.
        /// @return Whether it supplies a particle effect in place of a textured quad.
        bool ParticleOnly(const black::WeaponDefinition& definition)
        {
            return definition.Flash && !definition.Flash->Textures.front() &&
                   (definition.Name == *black::ResourceKey::Encode("BG1_SHG") || definition.Name == *black::ResourceKey::Encode("BG1_RM1"));
        }

        /// @param definition Weapon selected at the time of emission.
        /// @param stage Active phase of the burst.
        /// @return Native alpha, or an envelope for the SPAS profile whose texture alphas are all zero.
        unsigned Alpha(const black::WeaponDefinition& definition, unsigned stage)
        {
            constexpr std::array<unsigned, 3> ParticleAlpha = { 190, 130, 48 };
            const auto& profile = *definition.Flash;
            if (ParticleOnly(definition) && profile.Alpha == std::array<std::uint32_t, 3>{})
                return ParticleAlpha[stage];
            return profile.Alpha[stage];
        }

        /// Compiled from assets/shaders, in the same portable form as the title shaders.
        constexpr std::uint32_t Vertex[] =
#include "Muzzle.vert.inc"
            ;
        /// Shades the main muzzle flash.
        constexpr std::uint32_t Fragment[] =
#include "Muzzle.frag.inc"
            ;

        /// Projects the secondary vent flash.
        constexpr std::uint32_t GapVertex[] =
#include "Vent.vert.inc"
            ;
        /// Shades the gas escaping through the vent.
        constexpr std::uint32_t GapFragment[] =
#include "Vent.frag.inc"
            ;

        /// Projects the P90 sight window.
        constexpr std::uint32_t RingVertex[] =
#include "Ring.vert.inc"
            ;
        /// Composites the glass and collimated reticle.
        constexpr std::uint32_t RingFragment[] =
#include "Ring.frag.inc"
            ;

        /// Covers the P90 light collector target.
        constexpr std::uint32_t CollectorVertex[] =
#include "Collector.vert.inc"
            ;
        /// Samples scene luminance for the reticle.
        constexpr std::uint32_t CollectorFragment[] =
#include "Collector.frag.inc"
            ;

        /// Identified by its size, distinct from any number of regular flash records.
        struct VentedFlash
        {
            FlashProjection Main; ///< Primary flash at the muzzle.
            VentProjection Gap;   ///< Gas escaping through the cylinder gap.
        };

        static_assert(sizeof(VentedFlash) % sizeof(FlashProjection) && offsetof(VentedFlash, Gap) == sizeof(FlashProjection));

        /// @param value Counter independent of the title's random streams.
        /// @return Scrambled bits for the four independent noise channels.
        constexpr std::uint32_t Mix(std::uint32_t value) noexcept
        {
            value ^= value >> 16;
            value *= 0x7feb352du;
            value ^= value >> 15;
            value *= 0x846ca68bu;
            return value ^ (value >> 16);
        }
    }

    constinit const foundry::game::CodeSite MuzzleFlash::Start = { { 0x00159D82 }, "C6 86 C9 00 00 00 00 59 C3" };

    constinit const std::array<foundry::game::CodeSite, 7> MuzzleFlash::Sites = { {
        { { 0x0016B499 }, "E8 ? ? ? ? 83 C4 08 E8 ? ? ? ? 5F 5B 8B E5" },
        { { 0x000D4B09 }, "E8 ? ? ? ? 83 C4 10 5F 5E 8B E5 5D C3" },
        { { 0x001DBF17 }, "8B 48 10 0B 48 14 74 30 8B 43 04 8B 90 F0 00 00 00" },
        { { 0x001DBF4F }, "8B 43 0C 83 38 00 C6 44 24 17 00" },
        { { 0x0016B213 }, "85 C9 0F 84 ? ? ? ? 0F BE C0 83 E8 00" },
        { { 0x0016B21B }, "0F BE C0 83 E8 00 74 30 48 74 1A" },
        { { 0x0016B27C }, "85 DB 0F 84 ? ? ? ? 8B 0D ? ? ? ? F3 0F" },
    } };

    constinit const std::array<foundry::game::CodeSite, 2> MuzzleFlash::ActorSites = { {
        { { 0x00176DDD }, "50 8D 44 24 24 E9 ? ? ? ? 8B CB 6B C9 70" },
        { { 0x00178CE0 }, "8D B3 F0 E1 04 00 E8 ? ? ? ? 5F 5E 5B 59 C2 04 00" },
    } };

    MuzzleFlash::MuzzleFlash(foundry::ModContext& context, bool actors) :
        host(context.Host)
    {
        using namespace foundry::host::render;
        constexpr unsigned Side = 128;
        std::vector<std::uint32_t> tile(Side * Side);
        for (unsigned i = 0; i < tile.size(); ++i)
            tile[i] = Mix(i + 1);
        auto& renderer = *host.Renderer;
        vertex = renderer.CreateShader(ShaderStage::Vertex, Vertex);
        fragment = renderer.CreateShader(ShaderStage::Fragment, Fragment);
        gapVertex = renderer.CreateShader(ShaderStage::Vertex, GapVertex);
        gapFragment = renderer.CreateShader(ShaderStage::Fragment, GapFragment);
        noise = renderer.CreateTexture({ TextureType::Texture2D, { Side, Side } });
        renderer.UpdateTexture(noise, 0, 0, std::as_bytes(std::span(tile)), Side * sizeof(std::uint32_t));
        renderer.AddObserver(*this);
        if (actors && vertex && fragment && noise)
        {
            ringVertex = renderer.CreateShader(ShaderStage::Vertex, RingVertex);
            ringFragment = renderer.CreateShader(ShaderStage::Fragment, RingFragment);
            if (ringVertex && ringFragment)
            {
                collectorVertex = renderer.CreateShader(ShaderStage::Vertex, CollectorVertex);
                collectorFragment = renderer.CreateShader(ShaderStage::Fragment, CollectorFragment);
                if (collectorVertex && collectorFragment)
                    collector = renderer.CreateTarget({ { 1, 1 }, Format::BGRA8 });
            }
            ObserveActors(context);
        }

        // Both shotguns set up the same flash and sizes but request a separate particle instead.
        // Keep the native transform, including its sight and suppressor adjustments. The texture
        // binder at 0xC6420 accepts null. The draw below consumes no title textures.
        context.Hooks.HookInstruction(Sites[Particle].Address, [](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<const black::WeaponInstance> weapon(cpu.GetRegister(Register::EDX));
            if (weapon && weapon->Definition && ParticleOnly(*weapon->Definition))
                cpu.ContinueAt(Sites[AfterParticle].Address);
        });
        context.Hooks.HookInstruction(Sites[Texture].Address, [](bjit::hook::InstructionContext& cpu)
        {
            if (!cpu.GetRegister(Register::ECX))
            {
                const foundry::GPointer<const black::MuzzleFlash> flash(cpu.GetRegister(Register::ESI));
                if (flash && flash->Definition && ParticleOnly(*flash->Definition))
                    cpu.ContinueAt(Sites[SelectStage].Address);
            }
        });
        context.Hooks.HookInstruction(Sites[Opacity].Address, [](bjit::hook::InstructionContext& cpu)
        {
            if (!cpu.GetRegister(Register::EBX))
            {
                const foundry::GPointer<const black::MuzzleFlash> flash(cpu.GetRegister(Register::ESI));
                cpu.GetRegister(Register::EBX) = Alpha(*flash->Definition, flash->Stage);
            }
        });
        context.Hooks.HookInstruction(Sites[Draw].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            // DrawPrimitiveUP(5, 6, flash, 32). The transposed c112 matrix lives in the caller's
            // aligned stack frame at +0x10 before these four arguments are pushed (0xD4A9D).
            const auto stack = cpu.GetRegister(Register::ESP);
            const foundry::GPointer<const black::MuzzleFlash> flash(bjit::guest::Load<std::uint32_t>(stack + 8));
            if (!flash || !flash->Definition || !flash->Definition->Flash)
                return;
            const auto name = flash->Definition->Name;
            if (name == *black::ResourceKey::Encode("BG1_RPG") || name == *black::ResourceKey::Encode("BG1_GRL"))
                return;
            const auto& profile = *flash->Definition->Flash;
            const auto stage = flash->Stage;
            if (stage >= profile.Size.size() || !(profile.Size[stage] > 0.f))
                return;
            const foundry::GPointer<const FlashProjection::Transform> matrix(stack + 0x20);
            if (const auto draw = FlashProjection::Project(*matrix, stage, Alpha(*flash->Definition, flash->Stage), Mix(seed)))
            {
                waitForFlash = false;
                const auto* opening = VentProjection::Find(name);
                const auto* world = opening ? black::World::Get() : nullptr;
                const float age = world ? world->Timer.Time - fired : 1.f;
                const float duration = opening && opening->Cylinder ? .024f : .042f;
                if (gapVertex && gapFragment && opening && world && age >= 0.f && age < duration)
                {
                    const auto weapon = world->Local.Carried.Weapon;
                    const float extension = weapon && weapon->Suppressed ? profile.SuppressorOffset : 0.f;
                    auto pulse = draw->Pulse;
                    pulse[3] = (opening->Cylinder ? .48f : .21f) * (1.f - age / duration);
                    const VentedFlash shot = { *draw, VentProjection::Project(*opening, *matrix, flash->Angle, profile.Size[stage], extension, pulse) };
                    host.Direct3D->MarkPass(*this, std::as_bytes(std::span(&shot, 1)));
                }
                else
                    host.Direct3D->MarkPass(*this, std::as_bytes(std::span(&*draw, 1)));
                cpu.Skip();
            }
        });
    }

    std::uint32_t MuzzleFlash::Fire() noexcept
    {
        if (const auto* world = black::World::Get())
            fired = world->Timer.Time;
        seed += 0x9e3779b9u;
        return Mix(seed);
    }

    void MuzzleFlash::ObserveActors(foundry::ModContext& context)
    {
        materials.emplace(*host.Renderer, context.Directory);
        observing = host.GPU->AttachScene(*this);
        if (!observing)
            return;
        context.Hooks.HookInstruction(ActorSites[0].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            Capture(cpu);
        });
        // Both the scene effects and the hands must precede the glass.
        // BLACK can draw the viewmodel on either side of the effects.
        context.Hooks.HookFunction(black::DrawList::Draw, [this](auto& original, foundry::GPointer<black::DrawList> list)
        {
            const auto* display = black::Display::Get();
            if (display && list.Get() == display->SceneLists.data() && count && frame == *black::GameTimer::Frame && display->Camera.Render)
                Project(*display->Camera.Render);
            const bool weaponList = display && list.Get() == &display->Viewmodel;
            original(list);
            if (!weaponList || !HasRingSight())
                return;
            const auto* world = black::World::Get();
            if (!world || !world->Local.Carried.Weapon)
                return;
            const auto definition = world->Local.Carried.Weapon->Definition;
            if (!definition || !SightMesh::IsP90(definition->Name))
                return;
            waitForFlash = effectsFrame != *black::GameTimer::Frame;
            if (!waitForFlash)
                host.Direct3D->MarkPass(*this, { &Glass, 1 });
        });
        context.Hooks.HookInstruction(ActorSites[1].Address, [this](bjit::hook::InstructionContext&)
        {
            if (visible && frame == *black::GameTimer::Frame)
                host.Direct3D->MarkPass(*this, std::as_bytes(std::span(draws).first(visible)));
            visible = count = 0;
            effectsFrame = *black::GameTimer::Frame;
        });
        // A player billboard consumes the pane in its own pass. If the
        // call at 0x178CE6 drew nothing, submit just the pane on return.
        if (HasRingSight())
            context.Hooks.HookInstruction(ActorSites[1].Address + 11, [this](bjit::hook::InstructionContext&)
            {
                if (waitForFlash)
                {
                    host.Direct3D->MarkPass(*this, { &Glass, 1 });
                    waitForFlash = false;
                }
            });
    }

    void MuzzleFlash::Capture(bjit::hook::InstructionContext& cpu)
    {
        const foundry::GPointer<const black::AttachedEffect> effect(cpu.GetRegister(Register::EAX));
        const auto* world = black::World::Get();
        if (!world || !effect || !effect->Definition || !std::string_view(effect->Definition.Get(), 12).starts_with("MZ_A_"))
            return;
        // The attachment is created before the simulation advances. Its first update
        // must show a burst even if the whole envelope fits in one long frame.
        const float age = world->Timer.Time - effect->Start;
        if (!(age >= 0.f) || (effect->Layers.front() && age > .101f))
            return;
        const foundry::GPointer<const black::WeaponInstance> weapon(cpu.GetRegister(Register::EDI));
        if (!weapon || !weapon->Definition || !weapon->Definition->Flash)
            return;
        const auto& definition = *weapon->Definition;
        if (definition.Name == *black::ResourceKey::Encode("BG1_RPG") || definition.Name == *black::ResourceKey::Encode("BG1_GRL"))
            return;
        const unsigned stage = !effect->Layers.front() || age < .034f ? 0 : age < .068f ? 1
                                                                                        : 2;
        const auto alpha = Alpha(definition, stage);
        const auto size = definition.Flash->Size[stage];
        if (!alpha || !(size > 0.f))
            return;
        if (frame != *black::GameTimer::Frame)
        {
            frame = *black::GameTimer::Frame;
            visible = count = 0;
        }
        std::size_t i = 0;
        while (i < count && bursts[i].Owner != weapon.GetAddress())
            ++i;
        if (i == Capacity || (i < count && bursts[i].Start > effect->Start))
            return;
        const foundry::GPointer<const black::MuzzleTransform> muzzle(cpu.GetRegister(Register::ESP) + 0x20);
        const auto salt = std::bit_cast<std::uint32_t>(effect->Start) ^ effect.GetAddress();
        bursts[i] = { weapon.GetAddress(), *muzzle, size, effect->Start, stage, alpha, Mix(salt) };
        count = std::max(count, i + 1);
    }

    void MuzzleFlash::Project(const black::RenderCamera& camera)
    {
        visible = 0;
        for (const auto& burst : std::span(bursts).first(count))
        {
            const auto matrix = FlashProjection::World(camera, burst.Muzzle, burst.Size);
            if (const auto draw = FlashProjection::Project(matrix, burst.Stage, burst.Alpha, burst.Seed))
                draws[visible++] = *draw;
        }
        if (visible)
        {
            // Consumed on the recording thread without breaking the world's render pass.
            host.Direct3D->MarkPass(*this, { &BeginFlashes, 1 });
        }
    }

    std::span<const std::byte> MuzzleFlash::RecordMarker(std::span<const std::byte> data) noexcept
    {
        if (data.size() == 1)
        {
            if (data.front() == BeginFlashes)
                replacing = host.Renderer->GetFrameIndex();
            else if (data.front() == Glass && sightFrame == host.Renderer->GetFrameIndex())
            {
                sightFrame.reset();
                return std::as_bytes(std::span(&sight.Projection, 1));
            }
            return {};
        }
        // A world marker can be a single flash too. Only the player
        // marker consumes the lens held back at the end of the list.
        const auto current = host.Renderer->GetFrameIndex();
        const bool actors = replacing == current;
        replacing.reset();
        if (!actors && data.size() == sizeof(FlashProjection) && sightFrame == current)
        {
            sightFrame.reset();
            std::memcpy(&sight.Flash, data.data(), data.size());
            return std::as_bytes(std::span(&sight, 1));
        }
        return data;
    }

    void MuzzleFlash::CaptureSight(const foundry::host::nv2a::Kelvin& registers, const foundry::host::render::DrawCall& call) noexcept
    {
        if (!HasRingSight() || call.Pipeline.Bindings[0].Stride != 36 || call.WideIndices ||
            call.Indices.size() != SightMesh::Equipped * 2 || !call.Pipeline.Blend.WriteMask)
            return;
        // The first two new faces start at the rebased vertex zero.
        constexpr std::uint16_t rim[] = { 0, 0, 1, 2, 3, 3, 4, 4, 5, 6, 7 };
        if (std::memcmp(call.Indices.data() + 4987 * 2, rim, sizeof(rim)))
            return;
        sightFrame.reset();
        if (sight.Projection.Project(registers.GetConstants()))
            sightFrame = host.Renderer->GetFrameIndex();
    }

    void MuzzleFlash::SceneDraw(const foundry::host::nv2a::Kelvin& registers, const foundry::host::shader::nv2a::FragmentShaderKey& fragmentKey, foundry::host::render::DrawCall& call) noexcept
    {
        using foundry::host::render::BlendFactor;
        if (call.Count == SightMesh::Equipped)
            CaptureSight(registers, call);
        // First-person strips use the 36-byte skin format and a spare third
        // texture stage. World weapons have separate 24-byte low-detail meshes.
        if (materials && host.GPU)
        {
            const auto stride = call.Pipeline.Bindings[0].Stride;
            const bool hasFreeStage = fragmentKey.Textures[2] == foundry::host::shader::nv2a::TextureKind::None;
            if (stride == 36 && hasFreeStage)
            {
                if (call.Count == GlockMesh::OriginalCount)
                    materials->Apply(call);
                else if (call.Count >= 3000)
                    materials->ApplyAtlas(call, registers, host.GPU->GetTextureCache(), false, true);
            }
            else if (stride == 24)
                materials->ApplyAtlas(call, registers, host.GPU->GetTextureCache(), true, hasFreeStage);
        }
        if (call.Count == PumpGrip::Count)
            grip.Fit(call);
        const auto& blend = call.Pipeline.Blend;
        if (!replacing || !blend.Enable || call.State.DepthWrite || blend.SourceColor != BlendFactor::SourceAlpha || blend.DestinationColor != BlendFactor::One ||
            call.Pipeline.Bindings[0].Stride != 28 || fragmentKey.StageProgram != 1 || fragmentKey.FinalInputs0 != 0xC || *replacing != host.Renderer->GetFrameIndex())
            return;
        // MZ_A's six-point sprite. The smoke, sparks and warm bloom are separate textures.
        // Preserve the original binding, vertices and tint for any scene lighting observer.
        constexpr std::uint64_t Star = 0x6f953c2a1dfbc79dULL;
        const auto stage = foundry::host::nv2a::TextureStageState::Capture(registers, 0);
        if (host.GPU->GetTextureCache().FindFingerprint(stage) == Star)
        {
            call.Pipeline.Blend.WriteMask = 0;
            call.Fallback.Blend.WriteMask = 0;
        }
    }

    MuzzleFlash::~MuzzleFlash()
    {
        if (host.GPUThread)
            host.GPUThread->Finish();
        auto& renderer = *host.Renderer;
        if (observing)
            host.GPU->DetachScene(*this);
        renderer.RemoveObserver(*this);
        renderer.DestroyTexture(noise);
        renderer.DestroyTarget(collector);
        if (collectorVertex)
            renderer.DestroyShader(collectorVertex);
        if (collectorFragment)
            renderer.DestroyShader(collectorFragment);
        if (ringVertex)
            renderer.DestroyShader(ringVertex);
        if (ringFragment)
            renderer.DestroyShader(ringFragment);
        renderer.DestroyShader(gapFragment);
        renderer.DestroyShader(gapVertex);
        renderer.DestroyShader(fragment);
        renderer.DestroyShader(vertex);
    }

    void MuzzleFlash::BeforeInterface(foundry::host::render::Backend&, const foundry::host::render::SceneInfo& scene)
    {
        if (markings)
            markings->Ready = scene.Frame == markings->Frame && scene.Source == markings->Source;
    }

    void MuzzleFlash::PassBegin(foundry::host::render::Backend& backend, const foundry::host::render::PassInfo& pass)
    {
        using namespace foundry::host::render;
        if (!markings || !pass.BackBuffer)
            return;
        if (markings->Frame != pass.Frame)
        {
            markings.reset();
            return;
        }
        if (!markings->Ready || !pass.Color || pass.Sample.Resolve)
            return;

        // The reticle is collimated. A foreground draw keeps it out of the
        // history of the objects behind the sight, even on generated frames.
        const PassInfo target = { .Frame = pass.Frame, .Index = pass.Index, .Color = pass.Color, .Size = pass.Size, .BackBuffer = true };
        constexpr auto Layer = OpticLayer::Reticle;
        DrawCall draw = {};
        draw.Count = 6;
        draw.Pipeline.VertexShader = ringVertex;
        draw.Pipeline.FragmentShader = ringFragment;
        draw.Pipeline.ColorFormat = backend.GetCapabilities().TitleColor;
        draw.Pipeline.Blend.Enable = true;
        draw.Pipeline.Blend.DestinationColor = BlendFactor::InverseSourceAlpha;
        draw.Pipeline.Blend.WriteMask = 7;
        draw.State.Viewport = { 0, 0, pass.Size.Width, pass.Size.Height };
        draw.State.Scissor = draw.State.Viewport;
        draw.VertexUniforms.Bytes = std::as_bytes(std::span(&markings->Lens, 1));
        draw.FragmentUniforms.Bytes = std::as_bytes(std::span(&Layer, 1));
        draw.Textures[0].Texture = noise;
        draw.Textures[1].Target = collector;
        backend.BeginPass(target);
        backend.Draw(target, draw);
        backend.EndPass(target);
        markings.reset();
    }

    void MuzzleFlash::PassEnd(foundry::host::render::Backend&, const foundry::host::render::PassInfo& pass)
    {
        surface.Observe(pass);
    }

    void MuzzleFlash::CollectLight(foundry::host::render::Backend& backend, const foundry::host::render::PassInfo& pass) const
    {
        using namespace foundry::host::render;
        // Read the finished scene before opening it again for the lens.
        // Sampling the active attachment would copy the entire frame.
        const PassInfo meter = { .Frame = pass.Frame, .Index = pass.Index, .Color = collector, .Size = { 1, 1 } };
        DrawCall draw = {};
        draw.Count = 3;
        draw.Pipeline.VertexShader = collectorVertex;
        draw.Pipeline.FragmentShader = collectorFragment;
        draw.Pipeline.ColorFormat = Format::BGRA8;
        draw.State.Viewport = { 0, 0, 1, 1 };
        draw.State.Scissor = draw.State.Viewport;
        draw.Textures[0].Target = pass.Color;
        backend.BeginPass(meter);
        backend.Draw(meter, draw);
        backend.EndPass(meter);
    }

    void MuzzleFlash::MarkedPass(foundry::host::render::Backend& backend, const foundry::host::render::PassInfo& pass, std::span<const std::byte> data)
    {
        using namespace foundry::host::render;
        const auto target = surface.Resolve(pass);
        const bool vented = data.size() == sizeof(VentedFlash);
        static_assert(sizeof(SightShot) == sizeof(FlashProjection) + sizeof(RingSight) && sizeof(SightShot) != sizeof(VentedFlash));
        const bool coated = data.size() == sizeof(SightShot) || data.size() == sizeof(RingSight);
        if (!target || data.empty() || (!coated && !vented && data.size() % sizeof(FlashProjection)))
            return;
        if (coated && collector)
            CollectLight(backend, pass);
        DrawCall draw = {};
        draw.Count = 6;
        draw.Pipeline.VertexShader = vertex;
        draw.Pipeline.FragmentShader = fragment;
        draw.Pipeline.ColorFormat = backend.GetCapabilities().TitleColor;
        draw.Pipeline.DepthFormat = Format::Depth24Stencil8;
        draw.Pipeline.Blend.Enable = true;
        draw.Pipeline.Blend.DestinationColor = BlendFactor::InverseSourceAlpha;
        draw.Pipeline.Blend.WriteMask = 7;
        draw.State.Viewport = { 0, 0, pass.Size.Width, pass.Size.Height };
        draw.State.Scissor = draw.State.Viewport;
        draw.State.OffsetX = target->Sample.X;
        draw.State.OffsetY = target->Sample.Y;
        draw.State.DepthTest = true;
        draw.Textures[0].Texture = noise;
        backend.BeginPass(*target);
        const auto pane = coated ? data.last(sizeof(RingSight)) : std::span<const std::byte>{};
        data = data.first(data.size() - pane.size());
        const auto gap = vented ? data.last(sizeof(VentProjection)) : std::span<const std::byte>{};
        data = data.first(data.size() - gap.size());
        while (!data.empty())
        {
            draw.VertexUniforms.Bytes = data.first(sizeof(FlashProjection));
            backend.Draw(*target, draw);
            data = data.subspan(sizeof(FlashProjection));
        }
        if (!gap.empty())
        {
            // Pass records are byte-aligned. Read only the strip length.
            std::uint32_t segments;
            std::memcpy(&segments, gap.data() + offsetof(VentProjection, Segments), sizeof(segments));
            draw.Count = 6 + 2 * segments * 6;
            draw.Pipeline.VertexShader = gapVertex;
            draw.Pipeline.FragmentShader = gapFragment;
            draw.VertexUniforms.Bytes = gap;
            backend.Draw(*target, draw);
        }
        if (!pane.empty())
        {
            draw.Pipeline.VertexShader = ringVertex;
            draw.Pipeline.FragmentShader = ringFragment;
            auto layer = OpticLayer::Complete;
            if (target->Sample.Resolve)
            {
                auto& next = markings.emplace();
                std::memcpy(&next.Lens, pane.data(), sizeof(next.Lens));
                next.Frame = pass.Frame;
                next.Source = pass.Color;
                layer = OpticLayer::Window;
            }
            draw.FragmentUniforms.Bytes = std::as_bytes(std::span(&layer, 1));
            draw.VertexUniforms.Bytes = pane;
            draw.Textures[1].Target = collector;
            backend.Draw(*target, draw);
        }
        backend.EndPass(*target);
    }
}
