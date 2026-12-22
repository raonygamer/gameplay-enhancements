#include <gameplay/MuzzleFlash.hpp>

#include <gameplay/FlashProjection.hpp>

#include <foundry/black/ResourceKey.hpp>
#include <foundry/black/Weapon.hpp>

#include <runner/d3d/Direct3D.hpp>
#include <runner/nv2a/GPUThread.hpp>
#include <runner/render/Backend.hpp>
#include <runner/render/Renderer.hpp>

#include <bjit/hook/Manager.hpp>

#include <vector>

namespace gameplay
{
    namespace
    {
        using bjit::guest::Register;

        /// Instruction sites verified together before any draws change.
        enum Site : std::size_t
        {
            Start,         ///< Reset of a new flash.
            Caller,        ///< Only caller of the billboard draw.
            Draw,          ///< Immediate triangles.
            Particle,      ///< First-person particle request after the flash starts.
            AfterParticle, ///< End of that request.
            Texture,       ///< Native texture check.
            SelectStage,   ///< Choose this stage's size and opacity.
            Opacity,       ///< Skip zero-alpha textures.
        };

        /// @param definition Weapon selected for the first-person flash.
        /// @return Whether it supplies a particle effect in place of a textured quad.
        bool ParticleOnly(const black::WeaponDefinition& definition)
        {
            return definition.Flash && !definition.Flash->Textures.front() &&
                   (definition.Name == *black::ResourceKey::Encode("BG1_SHG") || definition.Name == *black::ResourceKey::Encode("BG1_RM1"));
        }

        /// @param flash Active effect on the title thread.
        /// @return Native alpha, or an envelope for the SPAS profile whose texture alphas are all zero.
        unsigned Alpha(const black::MuzzleFlash& flash)
        {
            constexpr std::array<unsigned, 3> ParticleAlpha = { 190, 130, 48 };
            const auto& definition = *flash.Definition;
            const auto& profile = *definition.Flash;
            if (ParticleOnly(definition) && profile.Alpha == std::array<std::uint32_t, 3>{})
                return ParticleAlpha[flash.Stage];
            return profile.Alpha[flash.Stage];
        }

        /// Compiled from assets/shaders, in the same portable form as the title shaders.
        constexpr std::uint32_t Vertex[] =
#include "Muzzle.vert.inc"
            ;
        constexpr std::uint32_t Fragment[] =
#include "Muzzle.frag.inc"
            ;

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

    constinit const std::array<foundry::game::CodeSite, 8> MuzzleFlash::Sites = { {
        { { 0x00159D82 }, "C6 86 C9 00 00 00 00 59 C3" },
        { { 0x0016B499 }, "E8 ? ? ? ? 83 C4 08 E8 ? ? ? ? 5F 5B 8B E5" },
        { { 0x000D4B09 }, "E8 ? ? ? ? 83 C4 10 5F 5E 8B E5 5D C3" },
        { { 0x001DBF17 }, "8B 48 10 0B 48 14 74 30 8B 43 04 8B 90 F0 00 00 00" },
        { { 0x001DBF4F }, "8B 43 0C 83 38 00 C6 44 24 17 00" },
        { { 0x0016B213 }, "85 C9 0F 84 ? ? ? ? 0F BE C0 83 E8 00" },
        { { 0x0016B21B }, "0F BE C0 83 E8 00 74 30 48 74 1A" },
        { { 0x0016B27C }, "85 DB 0F 84 ? ? ? ? 8B 0D ? ? ? ? F3 0F" },
    } };

    MuzzleFlash::MuzzleFlash(foundry::ModContext& context) :
        host(context.Runner)
    {
        using namespace runner::render;
        constexpr unsigned Side = 128;
        std::vector<std::uint32_t> tile(Side * Side);
        for (unsigned i = 0; i < tile.size(); ++i)
            tile[i] = Mix(i + 1);
        auto& renderer = *host.Renderer;
        vertex = renderer.CreateShader(ShaderStage::Vertex, Vertex);
        fragment = renderer.CreateShader(ShaderStage::Fragment, Fragment);
        noise = renderer.CreateTexture({ TextureType::Texture2D, { Side, Side } });
        renderer.UpdateTexture(noise, 0, 0, std::as_bytes(std::span(tile)), Side * sizeof(std::uint32_t));
        renderer.AddObserver(*this);

        context.Hooks.HookInstruction(Sites[Start].Address, [this](bjit::hook::InstructionContext&)
        {
            seed += 0x9e3779b9u;
        });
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
                cpu.GetRegister(Register::EBX) = Alpha(*flash);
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
            if (const auto draw = FlashProjection::Project(*matrix, stage, Alpha(*flash), Mix(seed)))
            {
                host.Direct3D->MarkPass(*this, std::as_bytes(std::span(&*draw, 1)));
                cpu.Skip();
            }
        });
    }

    MuzzleFlash::~MuzzleFlash()
    {
        if (host.GPUThread)
            host.GPUThread->Finish();
        auto& renderer = *host.Renderer;
        renderer.RemoveObserver(*this);
        renderer.DestroyTexture(noise);
        renderer.DestroyShader(fragment);
        renderer.DestroyShader(vertex);
    }

    void MuzzleFlash::PassEnd(runner::render::Backend&, const runner::render::PassInfo& pass)
    {
        surface.Observe(pass);
    }

    void MuzzleFlash::MarkedPass(runner::render::Backend& backend, const runner::render::PassInfo& pass, std::span<const std::byte> data)
    {
        using namespace runner::render;
        const auto target = surface.Resolve(pass);
        if (!target || data.size() != sizeof(FlashProjection))
            return;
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
        draw.VertexUniforms.Bytes = data;
        draw.Textures[0].Texture = noise;
        backend.BeginPass(*target);
        backend.Draw(*target, draw);
        backend.EndPass(*target);
    }
}
