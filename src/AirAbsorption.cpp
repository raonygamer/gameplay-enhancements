#include <gameplay/AirAbsorption.hpp>

#include <foundry/black/Sound.hpp>

#include <bjit/hook/Manager.hpp>

#include <foundry/host/apu/Placement.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay
{
    namespace
    {
        using bjit::guest::Register;
        using Buffer3D = foundry::host::dsound::layout::Buffer3D; ///< A voice's DS3DBUFFER, for its modes.

        constexpr float Centibels = 100.f; ///< Hundredths of a decibel in a decibel.
    }

    /// @note At 0x8F69C the voices' frame update tests its voice's Flags, in EAX, for 0x1000000, to pan it itself
    ///       (0x8F6A7) or to hand Placement to the library (0x8F7C4). It comes there only after setting the
    ///       placement's position (0x8F57D, 0x8F65E) and seeing Flags' 0x10 (0x8F691).
    constinit const std::array<foundry::game::CodeSite, 1> AirAbsorption::Sites = { {
        { { 0x0008F69C }, "A9 00 00 00 01 0F 84 ? ? ? ? 8B 44 24 7C 55 8D 4C 24 38" },
    } };

    AirAbsorption::AirAbsorption(foundry::HookGroup& hooks, foundry::host::apu::Mixer& audio, const Air& air) :
        mixer(audio),
        reference(foundry::host::apu::PathLoss{}.HFReference),
        lossPerMetre(static_cast<float>(air.GetAbsorption(reference)) * Centibels)
    {
        hooks.HookInstruction(Sites[0].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const black::SoundVoice& voice = *black::SoundVoice::FromFlags(cpu.GetRegister(Register::EBP));
            if (!voice.Buffer || voice.Placement.Mode == Buffer3D::Disabled)
            {
                return;
            }
            const auto lock = mixer.Lock();
            const foundry::host::apu::Listener3D& listener = mixer.GetListener();
            const bool relative = voice.Placement.Mode == Buffer3D::HeadRelative;
            float offset[3];
            for (int axis = 0; axis < 3; ++axis)
            {
                offset[axis] = voice.Placement.Position[axis] - (relative ? 0.f : listener.Position[axis]);
            }
            const float metres = std::hypot(offset[0], offset[1], offset[2]) * listener.DistanceFactor * voice.Placement.DistanceFactor;
            mixer.SetPathLoss(voice.Buffer.GetAddress(), { .HFLevel = GetLoss(metres), .HFReference = reference });
        });
    }

    std::int32_t AirAbsorption::GetLoss(float metres) const noexcept
    {
        if (!(metres > 0.f))
        {
            return 0;
        }
        const float loss = std::min(lossPerMetre * metres, static_cast<float>(-MostLoss));
        return -static_cast<std::int32_t>(std::lrint(loss));
    }
}
