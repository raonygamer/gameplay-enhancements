#include <gameplay/MuzzlePlayback.hpp>

#include <gameplay/MuzzleBlast.hpp>

#include <foundry/GAllocator.hpp>
#include <foundry/Logger.hpp>
#include <foundry/black/FrontEnd.hpp>
#include <foundry/black/Game.hpp>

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
            Player, ///< First-person weapon.
            Bass,   ///< Its separate low-frequency layer.
            World,  ///< An AI weapon's channel.
            Burst,  ///< Whether the shot starts or renews a timed burst loop.
        };

        /// The player's report replaces two stock layers and should lead nearby fire.
        constexpr float PlayerGain = 2.2f;

        /// Keep squad gunfire audible among overlapping enemy shots.
        constexpr float SquadGain = 1.55f;

        /// The squad uses this group even from the common bank in level 06.
        constexpr std::uint8_t SquadGroup = 6;

        /// The weapon and bank chosen for a positional shot.
        struct Source
        {
            std::uint64_t Weapon; ///< The weapon's key, zero for a voice outside the table.
            bool Squad;           ///< True for the squad's own bank, even in the enemy mixer group.
        };

        /// Set only between the first-person report and its immediately following LF request (0x14CCE4).
        thread_local bool Replaced = false;

        /// Identifies a voice by its owning table entry, even when multiple guns share a sample key.
        ///
        /// @param voice Voice chosen by the level for this shooter.
        /// @return The weapon and its bank, or an empty source for an unknown voice.
        /// @note WeaponSound::Definition receives the GunVoice returned by the game's lookup at 0x1457E3.
        Source Identify(foundry::GPointer<const black::GunVoice> voice)
        {
            const black::World* const world = black::World::Get();
            const black::GunSoundTable* const table = world ? world->GunSounds.Get() : nullptr;
            if (!table || !table->Weapons)
            {
                return {};
            }
            const auto contains = [voice](foundry::GPointer<black::GunVoice> start, std::uint32_t count)
            {
                const auto offset = voice.GetAddress() - start.GetAddress();
                return start && offset % sizeof(black::GunVoice) == 0 && offset / sizeof(black::GunVoice) < count;
            };
            for (const auto& entry : std::span(table->Weapons.Get(), table->Count))
            {
                if (contains(entry.Common, entry.CommonCount))
                {
                    return { entry.Weapon, false };
                }
                if (contains(entry.Squad, entry.SquadCount))
                {
                    return { entry.Weapon, true };
                }
            }
            return {};
        }
    }

    /// @note The player's report at 0x14CCDD plays the weapon's own key (SG1 for a suppressor).
    ///       Its companion at 0x14CABB plays the LF sample. The AI call at 0x14B056 follows selection
    ///       of the burst, distant or silenced sample. All three have the channel and request at ESP and ESP+4.
    constinit const std::array<foundry::game::CodeSite, 4> MuzzlePlayback::Sites = { {
        { { 0x0014CCDD }, "E8 ? ? ? ? 8B C7 E8 ? ? ? ? 5F 8B E5 5D C3" },
        { { 0x0014CABB }, "E8 ? ? ? ? 5F 8B E5 5D C3 CC CC CC CC" },
        { { 0x0014B056 }, "E8 ? ? ? ? 5E 8B E5 5D C2 0C 00" },
        { { 0x0013FC40 }, "84 C9 74 ? 83 78 5C 02 75 ? 0F 57 C0 F3 0F 11 40 68" },
    } };

    MuzzlePlayback::MuzzlePlayback(foundry::HookGroup& hooks, const ProjectileTable& table, const foundry::ui::options::ModSettingsPage& options, std::size_t first) :
        projectiles(table),
        settings(options),
        enabled(first)
    {
        hooks.HookInstruction(Sites[Player].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            Replaced = Replace(cpu.GetRegister(Register::ESP), false);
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
            Replace(cpu.GetRegister(Register::ESP), true);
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
            if (!voice->ShotCount || voice->ShotCount > voice->Shots.size() || voice->Silenced)
            {
                return;
            }
            const auto* projectile = projectiles.Find(Identify(voice).Weapon);
            const std::lock_guard lock(mutex);
            if (projectile && projectile->Blast && made > PlayerCount)
            {
                cpu.GetRegister(Register::ECX) &= ~0xffu;
            }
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
        if (!mission || !system || !system->Arena || !system->Device)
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
        // The driver sets a play region relative to its shared buffer at 0x8E42C.
        // Only take space left in that buffer after the level's banks and cracks.
        foundry::GPointer<std::int16_t> memory;
        constexpr std::size_t Millisecond = MuzzleBlast::Rate / 1000;
        constexpr std::array Lengths = { MuzzleBlast::Samples, 250 * Millisecond, 200 * Millisecond, 150 * Millisecond, 125 * Millisecond, MuzzleBlast::Minimum };
        for (const auto length : Lengths)
        {
            frames = length;
            const auto bytes = static_cast<std::uint32_t>(frames * sizeof(std::int16_t) * Count);
            memory = black::SoundArena::Allocate(system->Arena, black::SoundArena::Level, bytes).As<std::int16_t>();
            if (memory)
            {
                break;
            }
        }
        if (!memory)
        {
            foundry::GAllocator::Free(format);
            foundry::Logger::Warn("muzzle: level sound memory full");
            return;
        }
        std::construct_at(format.Get());
        format->Rate = MuzzleBlast::Rate;
        format->Codec = black::WaveFormat::PCM.GetPointer();
        format->Size = static_cast<std::uint32_t>(frames * sizeof(std::int16_t));
        format->Bits = 16;
        format->Channels = 1;
        for (; made < Count; ++made)
        {
            Slot& slot = bank.Get()[made];
            slot = {};
            const auto samples = memory + static_cast<std::ptrdiff_t>(made * frames);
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
        foundry::Logger::Info("muzzle: {} waves of {} samples", made, frames);
    }

    bool MuzzlePlayback::Replace(bjit::guest::Address stack, bool positional)
    {
        if (!settings.IsEnabled(enabled))
        {
            return false;
        }
        const foundry::GPointer<black::SoundChannel> channel(bjit::guest::Load<std::uint32_t>(stack));
        const foundry::GPointer<black::PlayRequest> request(bjit::guest::Load<std::uint32_t>(stack + 4));
        if (!channel || !request || !request->Sample)
        {
            return false;
        }
        const std::uint64_t key = request->Sample->Key;
        float gain = PlayerGain;
        const ProjectileTable::Projectile* projectile = nullptr;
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
            if (!key || key == voice->Silenced)
            {
                return false;
            }
            const auto source = Identify(voice);
            projectile = projectiles.Find(source.Weapon);
            // BLACK multiplies the caller's gain by the stock sample trim (7x for the
            // opening AKs). Keep attenuation and remove boosts meant for quiet recordings.
            gain = source.Squad || request->Group == SquadGroup ? SquadGain : 1.f;
            gain /= std::max(1.f, voice->Gain);
            release = voice->HasBursts && key == voice->End;
        }
        else
        {
            projectile = MuzzleBlast::FindReport(projectiles, key);
        }
        if (!projectile || !projectile->Blast)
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
            if (release || !volume)
            {
                request->Gain = 0.f;
                return true;
            }
            auto samples = std::span(slot.Wave.Data.As<std::int16_t>().Get(), frames);
            if (!MuzzleBlast::Render(samples, *projectile, ++seed))
            {
                return false;
            }
            slot.Channel = channel;
            slot.Sample.Key = key;
            request->Sample = foundry::GPointer<black::SoundSample>::Of(&slot.Sample);
            request->Gain *= gain * static_cast<float>(volume) / 100.f;
            return true;
        }
        return false;
    }
}
