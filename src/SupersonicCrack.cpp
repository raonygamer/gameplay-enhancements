#include <gameplay/SupersonicCrack.hpp>

#include <gameplay/MachCone.hpp>
#include <gameplay/SoundTravel.hpp>

#include <foundry/GAllocator.hpp>
#include <foundry/HookGroup.hpp>
#include <foundry/Logger.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/Camera.hpp>
#include <foundry/black/FrontEnd.hpp>
#include <foundry/black/Weapon.hpp>
#include <foundry/ui/options/OptionCatalog.hpp>
#include <foundry/ui/options/SharedPages.hpp>

#include <bjit/hook/Manager.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <span>
#include <string>
#include <tuple>

namespace gameplay
{
    namespace
    {
        using bjit::guest::Register;
        using foundry::ui::options::ModSetting;

        /// Sites, by what each is.
        enum Site : std::size_t
        {
            TraceStart,       ///< The fire routine's trace loop's head, a segment's ShotTrace at ESP.
            TraceJoin,        ///< The trace's raycasts' join, the segment's end in its ShotTrace at ESP.
            PlayerTracer,     ///< The player's bullet's hit about to draw its tracer, its frame in EBP.
            PlayerTracerDone, ///< The same hit after its tracer, or past it.
            ChannelFrame,     ///< The sound frame about to hand every channel's gain to its voice, the system in EBX.
            SiteCount,
        };

        /// The SUPERSONIC page's settings, by their index in its definitions.
        enum Setting : std::size_t
        {
            Enabled,      ///< Whether the supersonic weapons crack, in place of their bullet-bys.
            Volume,       ///< The cracks' volume, in percent.
            OwnWhiz,      ///< Whether the player's own bullets keep the game's bullet-by.
            Reports,      ///< Whether to replace unsuppressed weapon sounds.
            ReportVolume, ///< Output level of generated reports.
            SettingCount,
        };

        /// Where the fire mode is in the player's bullet's hit routine's frame: its first argument.
        constexpr std::uint32_t FireModeArgument = 0x8;
        /// Bytes a wave holds.
        constexpr std::uint32_t WaveBytes = SupersonicCrack::WaveSamples * sizeof(std::int16_t);
        /// The quietest gain the pass-by player starts: SoundChannel::Play refuses 2^-16 and under (0xBBD35).
        constexpr float QuietestGain = 1.f / 65536.f;
        /// The air's pressure is in kilopascals.
        constexpr float PascalsPerKilopascal = 1000.f;
        /// The SUPERSONIC link's place on the AUDIO page: after the game's and the runtime's rows.
        constexpr std::int32_t PageOrder = 800;
        /// The alignment the game reads a request's positions at, with movaps (0x8DD60).
        constexpr std::uint32_t RequestAlignment = 16;

        /// A shot the thread is firing, of a weapon whose bullets crack.
        struct Firing
        {
            const ProjectileTable::Projectile* Projectile; ///< The weapon's bullets.
            black::Vector3 Listener;                       ///< Where the camera was.
            black::Vector3 Start;                          ///< Where the segment being traced starts.
            float Flown;                                   ///< Metres the pellet flew before that segment.
            float Arrival;                                 ///< Seconds from the shot until the loudest crack arrives.
            black::Vector4 Source;                         ///< Where on the path that crack comes from.
            float Distance;                                ///< How far that is from the camera, in metres.
            CrackSound Sound;                              ///< Its sound; of zero peak for no crack yet.
            std::optional<float> Ground;                   ///< The ground's height under the player, where the camera is.
        };

        /// The shot the thread is firing, while its weapon's bullets crack.
        thread_local Firing* Fired = nullptr;
        /// Set while the thread draws the tracer of a player's bullet whose bullet-by is silenced.
        thread_local bool Quiet = false;

        /// Marks the thread as firing a shot for its lifetime.
        class FiringScope
        {
        public:
            /// @param firing The shot, which outlives this.
            explicit FiringScope(Firing& firing) noexcept :
                previous(Fired)
            {
                Fired = &firing;
            }

            /// Restores the shot fired before, also when the game's call ends the hook.
            ~FiringScope()
            {
                Fired = previous;
            }

            /// Keeps one mark.
            FiringScope(const FiringScope&) = delete;
            /// Keeps one mark.
            FiringScope& operator=(const FiringScope&) = delete;

        private:
            Firing* previous; ///< The shot fired before.
        };

        /// @param point A point with a fourth component.
        /// @return Its three spatial components.
        black::Vector3 ToVector3(const black::Vector4& point) noexcept
        {
            return { point[0], point[1], point[2] };
        }

        /// @param from One point.
        /// @param to The other.
        /// @return The distance between them, in metres.
        float Distance(const black::Vector3& from, const black::Vector3& to) noexcept
        {
            const float x = to[0] - from[0];
            const float y = to[1] - from[1];
            const float z = to[2] - from[2];
            return std::sqrt(x * x + y * y + z * z);
        }

        /// Takes value-initialized storage on the game's heap, kept for the title's lifetime: the mod stops only with it.
        ///
        /// @tparam T What it holds.
        /// @param count How many.
        /// @param alignment The alignment of the first, a power of two.
        /// @return The storage, or null if the game's heap has no room.
        template <typename T>
        foundry::GPointer<T> Take(std::uint32_t count, std::uint32_t alignment = 1)
        {
            const std::uint32_t bytes = count * static_cast<std::uint32_t>(sizeof(T));
            const foundry::GPointer<void> block = foundry::GAllocator::Allocate(bytes + alignment - 1);
            if (!block)
            {
                return nullptr;
            }
            const foundry::GPointer<T> storage((block.GetAddress() + alignment - 1) & ~(alignment - 1));
            std::uninitialized_value_construct_n(storage.Get(), count);
            return storage;
        }
    }

    /// @note The fire routine's trace loop starts each segment at 0x1DC210 and joins its raycasts at 0x1DC33A, its
    ///       stack pointer at the frame's base at both (black::ShotTrace). The player's bullet's hit routine
    ///       (0x1DB910) reaches its tracer, with BL clear for a bullet-by, at 0x1DBAB2 and goes on at 0x1DBAC3. The
    ///       sound system's frame (0xBDBE0) hands each channel's gain and pitch to its voice (0xBDC01, 0xB9CA8) and
    ///       runs the players' frames after (0xBDC25): a sound started from one of those plays its first frame at the
    ///       gain its channel's last sound had.
    constinit const std::array<foundry::game::CodeSite, 5> SupersonicCrack::Sites = { {
        { { 0x001DC210 }, "83 3B 04 8A 44 24 13 C6 44 24 14 00 75 ?" },
        { { 0x001DC33A }, "8A 44 24 12 84 C0 0F 84 ? ? ? ? F3 0F 10 4C 24 1C F3 0F 10 84 24 90 00 00 00" },
        { { 0x001DBAB2 }, "8B 15 90 19 2D 00 81 C2 C0 E2 04 00 E8 ? ? ? ? 8B 75 08 83 3E 04" },
        { { 0x001DBAC3 }, "8B 75 08 83 3E 04 74 ? 8B 47 24 85 C0" },
        { { 0x000BDBFB }, "8D 83 08 B3 00 00 E8 ? ? ? ? 8B 83 88 D3 00 00 33 F6" },
    } };

    static_assert(Site::SiteCount == std::tuple_size_v<decltype(SupersonicCrack::Sites)>);

    SupersonicCrack::SupersonicCrack(foundry::ModContext& context, const ProjectileTable& table, const Air& air, bool reports) :
        projectiles(table),
        pressure(air.Pressure * PascalsPerKilopascal),
        settings(context, {
                              ModSetting::Toggle("supersonic_crack", "gameplay-enhancements/supersonic_crack", true),
                              ModSetting::Range("crack_volume", "gameplay-enhancements/crack_volume", 100, 0, 200, 10, "%"),
                              ModSetting::Toggle("own_bullet_whiz", "gameplay-enhancements/own_bullet_whiz", false),
                              ModSetting::Toggle("muzzle_blast", "gameplay-enhancements/muzzle_blast", true),
                              ModSetting::Range("muzzle_volume", "gameplay-enhancements/muzzle_volume", 100, 0, 200, 10, "%"),
                          })
    {
        static_assert(Setting::SettingCount == 5);
        if (reports)
        {
            muzzle.emplace(context.Hooks, table, settings, Reports);
        }
        held.reserve(Capacity);
        const auto& sound = foundry::ui::options::pages::Sound;
        foundry::GetRuntime().GetOptions().Page(sound.ID, std::string(sound.Title), sound.Order)->Add(settings.MakeLink(std::string(PageKey), Enabled, reports ? SettingCount : Reports), PageOrder);

        foundry::HookGroup& hooks = context.Hooks;
        hooks.HookFunction(black::FireMode::Fire, [this](auto& original, foundry::GPointer<black::FireMode> mode)
        {
            const ProjectileTable::Projectile* const projectile = FindCracking(mode.GetAddress());
            const black::Camera* const camera = black::Camera::Get();
            if (!projectile || !camera)
            {
                original(mode);
                return;
            }
            Firing firing = {};
            firing.Projectile = projectile;
            firing.Listener = ToVector3(camera->Position);
            if (const black::World* const level = black::World::Get())
            {
                firing.Ground = level->Local.Position[1];
            }
            {
                const FiringScope scope(firing);
                original(mode);
            }
            shots.fetch_add(1, std::memory_order_relaxed);
            if (firing.Sound.Direct.Peak > 0.f)
            {
                foundry::Logger::Debug("crack: source {:.1f} m, gain {:.2f}, delay {:.0f} ms, shots {}", firing.Distance, firing.Sound.GetGain(), firing.Arrival * 1000.f, shots.exchange(0, std::memory_order_relaxed));
                Hold(firing.Arrival, { 0.f, firing.Source, firing.Distance, firing.Sound });
            }
        });
        hooks.HookInstruction(Sites[Site::TraceStart].Address, [](bjit::hook::InstructionContext& cpu)
        {
            if (!Fired)
            {
                return;
            }
            const foundry::GPointer<const black::ShotTrace> trace(cpu.GetRegister(Register::ESP));
            if (trace->Ricochets == 0)
            {
                Fired->Flown = 0.f;
            }
            Fired->Start = ToVector3(trace->Origin);
        });
        hooks.HookInstruction(Sites[Site::TraceJoin].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            if (!Fired)
            {
                return;
            }
            const foundry::GPointer<const black::ShotTrace> trace(cpu.GetRegister(Register::ESP));
            const black::Vector3 end = ToVector3(trace->Hit ? trace->Impact : trace->End);
            const float length = Distance(Fired->Start, end);
            const ProjectileTable::Projectile& projectile = *Fired->Projectile;
            const black::Vector3 direction = ToVector3(trace->Direction);
            if (const std::optional<MachCone> cone = MachCone::Find(Fired->Start, direction, length, projectile.Speed, Fired->Listener, SoundTravel::SpeedOfSound))
            {
                const NWave wave = NWave::Find(cone->Mach, cone->Miss, projectile.Diameter, projectile.Length, pressure, SoundTravel::SpeedOfSound);
                if (wave.Peak > Fired->Sound.Direct.Peak)
                {
                    Fired->Sound = { wave, {}, 0.f };
                    // The ground's reflection reaches the camera as the cone reaches its image under the ground.
                    if (Fired->Ground && Fired->Listener[1] > *Fired->Ground)
                    {
                        const black::Vector3 image = { Fired->Listener[0], 2.f * *Fired->Ground - Fired->Listener[1], Fired->Listener[2] };
                        if (const std::optional<MachCone> echo = MachCone::Find(Fired->Start, direction, length, projectile.Speed, image, SoundTravel::SpeedOfSound))
                        {
                            Fired->Sound.Reflected = NWave::Find(echo->Mach, echo->Miss, projectile.Diameter, projectile.Length, pressure, SoundTravel::SpeedOfSound);
                            Fired->Sound.Delay = echo->Arrival - cone->Arrival;
                        }
                    }
                    Fired->Arrival = Fired->Flown / projectile.Speed + cone->Arrival;
                    Fired->Source = { cone->Source[0], cone->Source[1], cone->Source[2], trace->Origin[3] };
                    Fired->Distance = Distance(cone->Source, Fired->Listener);
                }
            }
            Fired->Flown += length;
        });
        hooks.HookFunction(black::PassBySound::BulletBy, [](auto& original, foundry::GPointer<const black::Vector4> end, foundry::GPointer<const black::Vector4> start, foundry::GPointer<black::PassBySound> player)
        {
            if (!Fired && !Quiet)
            {
                original(end, start, player);
            }
        });
        hooks.HookInstruction(Sites[Site::PlayerTracer].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            Quiet = !settings.IsEnabled(Setting::OwnWhiz) && FindCracking(bjit::guest::Load<std::uint32_t>(cpu.GetRegister(Register::EBP) + FireModeArgument));
        });
        hooks.HookInstruction(Sites[Site::PlayerTracerDone].Address, [](bjit::hook::InstructionContext&)
        {
            Quiet = false;
        });
        hooks.HookFunction(black::SoundOutput::Configure, [this](auto& original, std::uint32_t mode, foundry::GPointer<black::SoundOutput> output)
        {
            const foundry::GPointer<void> before = output ? output->Setup : foundry::GPointer<void>();
            const bool started = original(mode, output);
            if (output && output->Setup != before)
            {
                const bool mission = mode == black::SoundOutput::Mission;
                Prepare(mission);
                if (muzzle)
                {
                    muzzle->Prepare(mission);
                }
            }
            return started;
        });
        hooks.HookInstruction(Sites[Site::ChannelFrame].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<const black::SoundSystem> system(cpu.GetRegister(Register::EBX));
            if (system->Output && system->Output->PassBy)
            {
                Deliver(foundry::GPointer<black::SoundChannelPool>::Of(&system->Output->PassBy->Channels));
            }
        });
    }

    const ProjectileTable::Projectile* SupersonicCrack::FindCracking(bjit::guest::Address mode) const noexcept
    {
        if (!ready.load(std::memory_order_acquire) || !settings.IsEnabled(Setting::Enabled))
        {
            return nullptr;
        }
        const foundry::GPointer<const black::FireMode> fired(mode);
        const foundry::GPointer<const black::WeaponInstance> weapon = fired ? fired->Weapon : nullptr;
        if (!weapon || !weapon->Definition)
        {
            return nullptr;
        }
        const ProjectileTable::Projectile* const projectile = projectiles.Find(weapon->Definition->Name);
        if (!projectile || !(projectile->Speed > SoundTravel::SpeedOfSound) || !(projectile->Diameter > 0.f) || !(projectile->Length > 0.f))
        {
            return nullptr;
        }
        return projectile;
    }

    void SupersonicCrack::Hold(float arrival, const Crack& crack)
    {
        const std::lock_guard lock(mutex);
        const std::optional<Clock> clock = Advance();
        if (!clock)
        {
            return;
        }
        if (held.size() >= Capacity)
        {
            if (!full.test_and_set(std::memory_order_relaxed))
            {
                foundry::Logger::Warn("crack: held full capacity {}", Capacity);
            }
            return;
        }
        held.push_back(crack);
        held.back().Due = clock->Now + arrival;
    }

    void SupersonicCrack::Prepare(bool mission)
    {
        {
            const std::lock_guard lock(mutex);
            held.clear();
        }
        const std::lock_guard lock(soundMutex);
        ready.store(false, std::memory_order_release);
        if (made)
        {
            for (const Slot& slot : slots)
            {
                black::Wave::Destroy(slot.Wave);
            }
            made = false;
        }
        black::SoundSystem* const system = black::SoundSystem::Get();
        if (!mission || !system || !system->Arena || !system->Device)
        {
            return;
        }
        if (!format)
        {
            format = Take<black::WaveFormat>(1);
            request = Take<black::PlayRequest>(1, RequestAlignment);
            const foundry::GPointer<black::Wave> waves = Take<black::Wave>(WaveCount);
            const foundry::GPointer<black::SoundSample> samples = Take<black::SoundSample>(WaveCount);
            if (!format || !request || !waves || !samples)
            {
                format = nullptr;
                foundry::Logger::Error("crack: game heap full");
                return;
            }
            format->Rate = Rate;
            format->Codec = black::WaveFormat::PCM.GetPointer();
            format->Size = WaveBytes;
            format->Bits = 16;
            format->Channels = 1;
            for (std::size_t index = 0; index < WaveCount; ++index)
            {
                slots[index].Wave = waves + static_cast<std::ptrdiff_t>(index);
                slots[index].Sample = samples + static_cast<std::ptrdiff_t>(index);
                slots[index].Sample->Methods = black::SoundSample::Table.GetPointer();
                slots[index].Sample->Data = slots[index].Wave;
            }
        }
        const foundry::GPointer<void> memory = black::SoundArena::Allocate(system->Arena, black::SoundArena::Level, WaveCount * WaveBytes);
        if (!memory)
        {
            foundry::Logger::Warn("crack: sound memory full bytes {}", WaveCount * WaveBytes);
            return;
        }
        for (std::size_t index = 0; index < WaveCount; ++index)
        {
            Slot& slot = slots[index];
            slot.Samples = memory.As<std::int16_t>() + static_cast<std::ptrdiff_t>(index * WaveSamples);
            black::WavePlacement::Set(slot.Samples.As<void>(), WaveBytes);
            if (!black::Wave::Create(system->Device, format, format, 1, slot.Wave))
            {
                foundry::Logger::Error("crack: wave {} not made", index);
                for (std::size_t undone = 0; undone < index; ++undone)
                {
                    black::Wave::Destroy(slots[undone].Wave);
                }
                return;
            }
        }
        made = true;
        next = 0;
        ready.store(true, std::memory_order_release);
        foundry::Logger::Info("crack: waves {} at {:#x}", WaveCount, memory.GetAddress());
    }

    void SupersonicCrack::Deliver(foundry::GPointer<black::SoundChannelPool> pool)
    {
        thread_local std::vector<Crack> due;
        due.clear();
        {
            const std::lock_guard lock(mutex);
            const std::optional<Clock> clock = Advance();
            if (!clock || held.empty())
            {
                return;
            }
            const float until = clock->Now + clock->Step * 0.5f;
            const auto waiting = std::ranges::partition(held, [until](const Crack& crack)
            {
                return crack.Due > until;
            });
            for (const Crack& crack : waiting)
            {
                if (crack.Due >= clock->Now - Stale)
                {
                    due.push_back(crack);
                }
            }
            held.erase(waiting.begin(), waiting.end());
        }
        if (due.empty())
        {
            return;
        }
        const float volume = CrackSound::VolumeGain(static_cast<float>(settings.Value(Setting::Volume)));
        const std::lock_guard lock(soundMutex);
        if (!made)
        {
            return;
        }
        for (const Crack& crack : due)
        {
            const float gain = crack.Sound.GetGain() * volume;
            if (!(gain > QuietestGain))
            {
                continue;
            }
            const Slot* const slot = FindIdle(*pool);
            if (!slot)
            {
                return;
            }
            crack.Sound.Render(std::span<std::int16_t>(slot->Samples.Get(), WaveSamples), static_cast<float>(Rate), Amplitude * std::max(1.f, gain), rendered++);
            const foundry::GPointer<black::SoundChannel> channel = black::SoundChannelPool::Acquire(pool);
            if (!channel)
            {
                return;
            }
            // As the bullet-by's one-shot (0x14DD50), without its random pitch, placed with no rolloff to the
            // crack's own distance. Keep the default reverb send to bin 11. The bullet-by clears it at 0x14DE8A.
            black::PlayRequest& play = *request;
            play = *black::PlayRequest::Defaults;
            play.Position = crack.Source;
            play.Velocity = {};
            play.Sample = slot->Sample;
            play.Gain = std::min(1.f, gain);
            play.MinDistance = std::min(crack.Distance, play.MaxDistance);
            play.Group = black::PlayRequest::PassByGroup;
            play.Fields = black::PlayRequest::PositionField | black::PlayRequest::VelocityField | black::PlayRequest::SampleField | black::PlayRequest::GainField |
                          black::PlayRequest::MinDistanceField | black::PlayRequest::GroupField;
            black::SoundChannel::Play(nullptr, channel, request);
            channel->CustomBlock = 0;
            const float front = *black::PassBySound::FrontGain;
            const float surround = *black::PassBySound::SurroundGain;
            black::SoundChannel::SetSpeakerGains(channel, front, front, front, *black::PassBySound::LFEGain, surround, surround, *black::PassBySound::OverridePan);
        }
    }

    const SupersonicCrack::Slot* SupersonicCrack::FindIdle(const black::SoundChannelPool& pool)
    {
        const std::size_t count = std::min(static_cast<std::size_t>(std::max(pool.Count, 0)), pool.Slots.size());
        for (std::size_t tried = 0; tried < WaveCount; ++tried)
        {
            const std::size_t index = (next + tried) % WaveCount;
            const Slot& slot = slots[index];
            const bool playing = std::any_of(pool.Slots.begin(), pool.Slots.begin() + static_cast<std::ptrdiff_t>(count), [&slot](const black::SoundChannelSlot& entry)
            {
                return entry.Busy && entry.Channel && entry.Channel->Sample.GetAddress() == slot.Sample.GetAddress();
            });
            if (!playing)
            {
                next = (index + 1) % WaveCount;
                return &slot;
            }
        }
        return nullptr;
    }

    std::optional<SupersonicCrack::Clock> SupersonicCrack::Advance()
    {
        const black::World* const level = black::World::Get();
        if (!level || level != world || level->Timer.Time < last)
        {
            held.clear();
        }
        world = level;
        if (!level)
        {
            return std::nullopt;
        }
        last = level->Timer.Time;
        return Clock{ last, level->Timer.Delta };
    }
}
