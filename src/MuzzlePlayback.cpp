#include <gameplay/MuzzlePlayback.hpp>

#include <gameplay/MuzzleBlast.hpp>

#include <foundry/GAllocator.hpp>
#include <foundry/Logger.hpp>
#include <foundry/Runner.hpp>
#include <foundry/black/FrontEnd.hpp>
#include <foundry/black/Game.hpp>

#include <runner/dsound/DirectSound.hpp>

#include <bjit/hook/Manager.hpp>

#include <algorithm>
#include <memory>
#include <span>
#include <utility>

namespace gameplay
{
    namespace
    {
        using bjit::guest::Register;

        /// Where to intercept each sound, in Sites order.
        enum Site : std::size_t
        {
            Player,   ///< First-person weapon.
            Bass,     ///< Its separate low-frequency layer.
            World,    ///< An AI weapon's channel.
            Burst,    ///< Whether the shot starts or renews a timed burst loop.
            Priority, ///< Range test before ranking AI weapons.
            Dispatch, ///< Range test before acquiring a channel.
        };

        /// Set only between the first-person report and its immediately following LF request (0x14CCE4).
        thread_local bool Replaced = false;

        /// Identifies a voice by its owning table entry, even when multiple guns share a sample key.
        ///
        /// @param voice Voice chosen by the level for this shooter.
        /// @return Weapon key or zero for an unknown voice.
        /// @note WeaponSound::Definition receives the GunVoice returned by the game's lookup at 0x1457E3.
        std::uint64_t Weapon(foundry::GPointer<const black::GunVoice> voice)
        {
            const black::World* const world = black::World::Get();
            const black::GunSoundTable* const table = world ? world->GunSounds.Get() : nullptr;
            if (!table || !table->Weapons)
            {
                return 0;
            }
            const auto contains = [voice](foundry::GPointer<black::GunVoice> start, std::uint32_t count)
            {
                const auto offset = voice.GetAddress() - start.GetAddress();
                return start && offset % sizeof(black::GunVoice) == 0 && offset / sizeof(black::GunVoice) < count;
            };
            for (const auto& entry : std::span(table->Weapons.Get(), table->Count))
            {
                if (contains(entry.Common, entry.CommonCount) || contains(entry.Squad, entry.SquadCount))
                {
                    return entry.Weapon;
                }
            }
            return 0;
        }
    }

    /// @note The player's report at 0x14CCDD plays the weapon's own key (SG1 for a suppressor).
    ///       Its companion at 0x14CABB plays the LF sample. The AI call at 0x14B056 follows selection
    ///       of the burst, distant or silenced sample. All three have the channel and request at ESP and ESP+4.
    constinit const std::array<foundry::game::CodeSite, 6> MuzzlePlayback::Sites = { {
        { { 0x0014CCDD }, "E8 ? ? ? ? 8B C7 E8 ? ? ? ? 5F 8B E5 5D C3" },
        { { 0x0014CABB }, "E8 ? ? ? ? 5F 8B E5 5D C3 CC CC CC CC" },
        { { 0x0014B056 }, "E8 ? ? ? ? 5E 8B E5 5D C2 0C 00" },
        { { 0x0013FC40 }, "84 C9 74 ? 83 78 5C 02 75 ? 0F 57 C0 F3 0F 11 40 68" },
        { { 0x0014517F }, "0F 2F C8 0F 86 ? ? ? ? F3 0F 10 0D ? ? ? ? 0F 2F C8" },
        { { 0x0014E226 }, "0F 2F 46 6C 0F 86 ? ? ? ? 8B 54 24 28 3B 15 ? ? ? ?" },
    } };

    MuzzlePlayback::MuzzlePlayback(foundry::HookGroup& hooks, const ProjectileTable& table, const foundry::ui::options::ModSettingsPage& options, std::size_t first) :
        projectiles(table),
        settings(options),
        enabled(first)
    {
        hooks.HookInstruction(Sites[Player].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            Replaced = Replace(cpu, false);
        });
        hooks.HookInstruction(Sites[Bass].Address, [](bjit::hook::InstructionContext& cpu)
        {
            if (std::exchange(Replaced, false))
            {
                const foundry::GPointer<black::PlayRequest> request(bjit::guest::Load<std::uint32_t>(cpu.GetRegister(Register::ESP) + 4));
                request->Gain = 0.f;
            }
        });
        hooks.HookInstruction(Sites[World].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            Replace(cpu, true);
        });
        hooks.HookInstruction(Sites[Burst].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            // CL holds the burst flag loaded at 0x13FC3A. For a ready weapon take the
            // game's one-shot branch (0x13FC6D) once per arriving signal. Otherwise its
            // timer (0x13FD04) can play more reports than the shooter fired.
            if (!(cpu.GetRegister(Register::ECX) & 0xffu) || !settings.IsEnabled(enabled))
            {
                return;
            }
            const foundry::GPointer<const black::WeaponSound> sound(cpu.GetRegister(Register::EAX));
            constexpr std::uint32_t Ready = 2;
            if (!sound || sound->State != Ready || !sound->Definition)
            {
                return;
            }
            const auto voice = sound->Definition.As<const black::GunVoice>();
            // A one-shot chooses a sample modulo ShotCount (0x14AEE5).
            if (!voice->ShotCount || voice->ShotCount > voice->Shots.size())
            {
                return;
            }
            const auto* projectile = projectiles.Find(Weapon(voice));
            const std::lock_guard lock(mutex);
            if (projectile && projectile->Blast && made > PlayerCount)
            {
                cpu.GetRegister(Register::ECX) &= ~0xffu;
            }
        });
        // Both comparisons precede Play. Only change the temporary limit for
        // supported shots that BLACK would otherwise discard. Keep the real distance
        // for prioritisation, distant sample selection, travel and spatial mixing.
        const auto extend = [this](bjit::hook::InstructionContext& cpu, float& limit)
        {
            const foundry::GPointer<const black::WeaponSound> sound(cpu.GetRegister(Register::ESI));
            if (sound->Distance < limit || sound->Distance >= MuzzleBlast::Range || !sound->Claimed || !settings.IsEnabled(enabled))
            {
                return;
            }
            const auto voice = sound->Definition.As<const black::GunVoice>();
            const auto* projectile = projectiles.Find(Weapon(voice));
            if (projectile && projectile->Blast)
            {
                const std::lock_guard lock(mutex);
                if (made > PlayerCount)
                {
                    limit = MuzzleBlast::Range;
                }
            }
        };
        hooks.HookInstruction(Sites[Priority].Address, [extend](bjit::hook::InstructionContext& cpu)
        {
            extend(cpu, cpu.GetXMM(1).F32[0]);
        });
        hooks.HookInstruction(Sites[Dispatch].Address, [extend](bjit::hook::InstructionContext& cpu)
        {
            extend(cpu, cpu.GetXMM(0).F32[0]);
        });
    }

    void MuzzlePlayback::Prepare(bool mission)
    {
        const std::lock_guard lock(mutex);
        while (made)
        {
            black::Wave::Destroy(foundry::GPointer<black::Wave>::Of(&bank.Get()[--made].Wave));
        }
        black::SoundSystem* const system = black::SoundSystem::Get();
        if (!mission || !system || !system->Device || !foundry::GetRunner().DirectSound)
        {
            return;
        }
        constexpr std::uint32_t Count = PlayerCount + WorldCount;
        if (!bank)
        {
            bank = foundry::GAllocator::Allocate<Slot>(Count);
            if (bank)
            {
                std::uninitialized_value_construct_n(bank.Get(), Count);
            }
        }
        const auto format = foundry::GAllocator::Allocate<black::WaveFormat>();
        if (!bank || !format)
        {
            foundry::GAllocator::Free(format);
            foundry::Logger::Warn("muzzle: no memory for descriptors");
            return;
        }
        if (!memory)
        {
            constexpr std::uint32_t Bytes = Count * MuzzleBlast::Samples * sizeof(std::int16_t);
            memory = foundry::GPointer<std::int16_t>(foundry::GetRunner().DirectSound->AllocateSampleBank(Bytes));
        }
        if (!memory)
        {
            foundry::GAllocator::Free(format);
            foundry::Logger::Warn("muzzle: cannot allocate DirectSound sample bank");
            return;
        }
        std::construct_at(format.Get());
        format->Rate = MuzzleBlast::Rate;
        format->Codec = black::WaveFormat::PCM.GetPointer();
        format->Size = static_cast<std::uint32_t>(MuzzleBlast::Samples * sizeof(std::int16_t));
        format->Bits = 16;
        format->Channels = 1;
        for (; made < Count; ++made)
        {
            Slot& slot = bank.Get()[made];
            slot = {};
            const auto samples = memory + static_cast<std::ptrdiff_t>(made * MuzzleBlast::Samples);
            black::WavePlacement::Set(samples.As<void>(), format->Size);
            const auto wave = foundry::GPointer<black::Wave>::Of(&slot.Wave);
            if (!black::Wave::Create(system->Device, format, format, made >= PlayerCount, wave))
            {
                foundry::Logger::Warn("muzzle: only {} of {} waves available", made, Count);
                break;
            }
            slot.Sample.Methods = black::SoundSample::Table.GetPointer();
            slot.Sample.Data = wave;
            slot.Sample.VariantCount = 1;
        }
        foundry::GAllocator::Free(format);
        foundry::Logger::Info("muzzle: {} waves of {} samples", made, MuzzleBlast::Samples);
    }

    bool MuzzlePlayback::Replace(bjit::hook::InstructionContext& cpu, bool positional)
    {
        if (!settings.IsEnabled(enabled))
        {
            return false;
        }
        const auto stack = cpu.GetRegister(Register::ESP);
        const foundry::GPointer<black::SoundChannel> channel(bjit::guest::Load<std::uint32_t>(stack));
        const foundry::GPointer<black::PlayRequest> request(bjit::guest::Load<std::uint32_t>(stack + 4));
        if (!channel || !request || !request->Sample)
        {
            return false;
        }
        const std::uint64_t key = request->Sample->Key;
        float gain = request->Gain;
        MuzzleBlast::Report report{};
        bool release = false;
        if (positional)
        {
            // The caller holds its WeaponSound in ESI (0x14E382). The callee saves it at
            // 0x14AE7A, directly above the two arguments pushed at 0x14AFFC and 0x14B018.
            const foundry::GPointer<const black::WeaponSound> sound(bjit::guest::Load<std::uint32_t>(stack + 8));
            if (!sound || !sound->Definition)
            {
                return false;
            }
            const auto voice = sound->Definition.As<const black::GunVoice>();
            if (!key)
            {
                return false;
            }
            // At 0x14AEB4 the distant sample wins even when BL selects the
            // suppressor. BL survives to Play, including for burst starts.
            const bool quiet = key == voice->Silenced || (key == voice->Distant && (cpu.GetRegister(Register::EBX) & 0xffu));
            report = { projectiles.Find(Weapon(voice)), quiet };
            gain = MuzzleBlast::WorldGain(sound->Distance, request->MinDistance, request->MaxDistance, voice->Gain, gain);
            release = voice->HasBursts && key == voice->End;
        }
        else
        {
            report = MuzzleBlast::FindReport(projectiles, key);
            // PlayerWeapon supplies a per-recording trim at 0x14CC25. The AK's
            // 0.60 and SPAS's 0.74 would unbalance generated samples relative
            // to the MP5 and M16A2 at 0.82. Keep mutes and the mixer downstream.
            constexpr float PlayerGain = 0.82f;
            gain = gain > 0x1p-16f ? PlayerGain : 0.f;
        }
        if (!report.Profile || !report.Profile->Blast)
        {
            return false;
        }
        const std::lock_guard lock(mutex);
        const std::size_t first = positional ? PlayerCount : 0;
        const std::size_t end = positional ? made : std::min(made, PlayerCount);
        for (std::size_t i = first; i < end; ++i)
        {
            Slot& slot = bank.Get()[i];
            if (slot.Channel && slot.Channel.GetAddress() != channel.GetAddress())
            {
                continue;
            }
            const auto volume = settings.Value(enabled + 1);
            if (release || !volume || !(gain > 0.f))
            {
                request->Gain = 0.f;
                return true;
            }
            auto samples = std::span(slot.Wave.Data.As<std::int16_t>().Get(), MuzzleBlast::Samples);
            if (!MuzzleBlast::Render(samples, *report.Profile, ++seed, report.Suppressed))
            {
                return false;
            }
            slot.Channel = channel;
            slot.Sample.Key = key;
            request->Sample = foundry::GPointer<black::SoundSample>::Of(&slot.Sample);
            if (positional)
            {
                // BLACK pans these voices itself (0x8F6A7). Leave its linear
                // attenuation outside the audible range so the pressure loss
                // computed at arrival is applied exactly once.
                request->MinDistance = std::max(request->MaxDistance, MuzzleBlast::Range);
                request->MaxDistance = request->MinDistance + 1.f;
            }
            request->Gain = gain * static_cast<float>(volume) / 100.f;
            return true;
        }
        return false;
    }
}
