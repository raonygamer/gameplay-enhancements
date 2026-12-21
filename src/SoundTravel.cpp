#include <gameplay/SoundTravel.hpp>

#include <gameplay/LeadIn.hpp>

#include <foundry/GAllocator.hpp>
#include <foundry/Logger.hpp>
#include <foundry/black/Camera.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay
{
    namespace
    {
        /// Set on a thread while it replays a held event, so that the replay reaches the game as it happened.
        thread_local bool Replaying = false;

        /// Where the impacts a thread queued again start in an impact player's queue, from its Resolve to its Play,
        /// which the frame update calls one after the other (0x151699 to 0x1516A5).
        struct ReplayedImpact
        {
            std::uint32_t Player; ///< The impact player's address, or zero for none.
            std::uint32_t First;  ///< The index of the first one in its queue.
        };

        /// The impacts the thread last queued again.
        thread_local ReplayedImpact Replayed = {};

        /// The flag that queues an impact not contesting, so that it plays whatever else its frame queued: an
        /// impact queued again already won its own frame's choice.
        constexpr std::uint32_t NotContesting = 0;

        /// Marks the thread as replaying for its lifetime.
        class Replay
        {
        public:
            /// Marks the thread.
            Replay() noexcept
            {
                Replaying = true;
            }

            /// Clears the mark, also when the game's call ends the hook.
            ~Replay()
            {
                Replaying = false;
            }

            /// Keeps one mark.
            Replay(const Replay&) = delete;
            /// Keeps one mark.
            Replay& operator=(const Replay&) = delete;
        };

        /// @param from One point.
        /// @param to The other.
        /// @return The distance between them, in metres, of their three spatial components.
        float Distance(const black::Vector4& from, const black::Vector4& to) noexcept
        {
            const float x = to[0] - from[0];
            const float y = to[1] - from[1];
            const float z = to[2] - from[2];
            return std::sqrt(x * x + y * y + z * z);
        }

        /// The thread's own place in the game's memory for what a replay passes by address.
        ///
        /// @tparam T What it holds.
        /// @return A 16-byte aligned place, or null if the game's heap has no room.
        /// @note Aligned within its block, as the game reads positions with movaps (0x13FC30, 0x13FFC3, 0x142851).
        ///       Kept for the title's lifetime: the mod stops only with the title.
        template <typename T>
        foundry::GPointer<T> GetScratch()
        {
            constexpr std::uint32_t Alignment = 16;
            thread_local foundry::GPointer<T> scratch;
            if (!scratch)
            {
                const foundry::GPointer<void> block = foundry::GAllocator::Allocate(sizeof(T) + Alignment - 1);
                if (block)
                {
                    scratch = foundry::GPointer<T>((block.GetAddress() + Alignment - 1) & ~(Alignment - 1));
                }
            }
            return scratch;
        }

        /// @param position Where a sound starts.
        /// @return How long it takes to reach the camera, in seconds, or zero without one.
        float GetTravelToCamera(const black::Vector4& position)
        {
            const black::Camera* const camera = black::Camera::Get();
            return camera ? Distance(position, camera->Position) / SoundTravel::SpeedOfSound : 0.f;
        }
    }

    SoundTravel::SoundTravel(foundry::HookGroup& hooks)
    {
        burstDelay.reserve(ShotCapacity);
        hooks.HookFunction(black::WeaponSound::Fire, [this](auto& original, foundry::GPointer<black::WeaponSound> sound, foundry::GPointer<const black::Vector4> position, float interval)
        {
            if (Replaying || !sound || !position || !sound->Definition || !Hold(sound, *position, interval))
            {
                original(sound, position, interval);
            }
        });
        hooks.HookFunction(black::WeaponSound::Update, [this](auto& original, foundry::GPointer<black::WeaponSound> sound, float elapsed)
        {
            Deliver(sound);
            original(sound, elapsed);
        });
        hooks.HookFunction(black::ImpactSound::Resolve, [this](auto& original, foundry::GPointer<black::ImpactSound> player)
        {
            if (player)
            {
                Replayed = { player.GetAddress(), Deliver(player) };
            }
            original(player);
        });
        hooks.HookFunction(black::ImpactSound::Play, [this](auto& original, foundry::GPointer<black::ImpactSound> player)
        {
            if (player)
            {
                Hold(player, Replayed.Player == player.GetAddress() ? Replayed.First : player->Count);
            }
            Replayed = {};
            original(player);
        });
        hooks.HookFunction(black::ExplosionSound::Announce, [this](auto& original, std::int32_t kind, foundry::GPointer<black::ExplosionSound> player, foundry::GPointer<const black::Vector4> position)
        {
            if (Replaying || kind == black::ExplosionSound::Silent || !player || !position || !Hold(Blast{ Part::Announced, kind, 0.f, *position, player }))
            {
                original(kind, player, position);
            }
        });
        hooks.HookFunction(black::ExplosionSound::Request, [this](auto& original, std::int32_t kind, foundry::GPointer<const black::Vector4> position, foundry::GPointer<black::ExplosionSound> player)
        {
            if (Replaying || kind == black::ExplosionSound::Silent || !player || !position || !Hold(Blast{ Part::Requested, kind, 0.f, *position, player }))
            {
                original(kind, position, player);
            }
        });
        hooks.HookFunction(black::ExplosionSound::Start, [this](auto& original, foundry::GPointer<black::ExplosionSound> player)
        {
            Deliver(player);
            original(player);
        });
        hooks.HookFunction(black::ExplosionSound::Schedule, [](auto& original, foundry::GPointer<black::ExplosionSound> player, foundry::GPointer<const black::Vector4> position, float delay, float duration, std::uint32_t first, std::uint32_t second)
        {
            original(player, position, position ? delay + GetTravelToCamera(*position) : delay, duration, first, second);
        });
        hooks.HookFunction(black::ExplosionSound::Bass, [this](auto& original, foundry::GPointer<const black::Vector4> position, float level)
        {
            if (Replaying || !position || !Hold(Blast{ Part::Bass, black::ExplosionSound::Silent, level, *position, {} }))
            {
                original(position, level);
            }
        });
        hooks.HookFunction(black::Hearing::Register, [this](auto& original, foundry::GPointer<const black::Vector4> position, foundry::GPointer<black::Hearing> hearing, std::uint32_t noise, float loudness, foundry::GPointer<black::Character> maker)
        {
            if (Replaying || !Travels(noise) || loudness <= 0.f || !position || !hearing || !Hold(hearing, noise, *position, loudness, maker))
            {
                original(position, hearing, noise, loudness, maker);
            }
        });
        hooks.HookFunction(black::AIBrain::Think, [this](auto& original, foundry::GPointer<black::AIBrain> brain)
        {
            Deliver(brain);
            original(brain);
        });
    }

    bool SoundTravel::Hold(foundry::GPointer<black::WeaponSound> sound, const black::Vector4& position, float interval)
    {
        const black::Camera* const camera = black::Camera::Get();
        if (!camera)
        {
            return false;
        }
        const std::lock_guard lock(mutex);
        const std::optional<Clock> clock = Advance();
        if (!clock)
        {
            return false;
        }
        const std::uint32_t listener = sound.GetAddress();
        const std::optional<float> lastDue = shotLine.Held.GetLastDue(listener);
        const auto started = burstDelay.find(listener);
        float delay = 0.f;
        if ((lastDue || sound->IsLooping()) && started != burstDelay.end())
        {
            delay = started->second;
        }
        else
        {
            delay = Distance(position, camera->Position) / SpeedOfSound;
            burstDelay.insert_or_assign(listener, delay);
        }
        // WeaponSound::Update signals the AI sound player after its turn for this frame.
        // The channel starts on the next step (0x14E240, 0x14B056). Count that step once.
        const float wait = std::max(0.f, delay - clock->Step);
        if (!lastDue && wait < clock->Step / 2)
        {
            return false;
        }
        // No shot passes one its weapon fired earlier.
        const float due = std::max(clock->Now + wait, lastDue.value_or(0.f));
        return Put(shotLine, listener, due, { sound->Definition, position, interval });
    }

    bool SoundTravel::Hold(foundry::GPointer<black::Hearing> hearing, std::uint32_t noise, const black::Vector4& position, float loudness, foundry::GPointer<black::Character> maker)
    {
        const foundry::GPointer<black::AIBrain> brain = hearing->Brain;
        if (!brain || !brain->Body)
        {
            return false;
        }
        const foundry::GPointer<black::Character> body = brain->Body;
        return Hold(noiseLine, brain.GetAddress(), position, body->Position, Noise{ hearing, body, maker, noise, loudness, position });
    }

    void SoundTravel::Hold(foundry::GPointer<black::ImpactSound> player, std::uint32_t count)
    {
        const black::Camera* const camera = black::Camera::Get();
        if (!camera)
        {
            return;
        }
        black::ImpactSound& sounds = *player;
        const std::uint32_t end = std::min({ count, sounds.Count, black::ImpactSound::Capacity });
        const std::lock_guard lock(mutex);
        const std::optional<Clock> clock = Advance();
        if (!clock)
        {
            return;
        }
        for (std::uint32_t index = 0; index < end; ++index)
        {
            black::ImpactEntry& sound = sounds.Queued[index];
            if (sound.Silent != 0)
            {
                continue;
            }
            const float delay = Distance(sound.Request.Position, camera->Position) / SpeedOfSound - GetLeadIn(sounds, sound);
            if (delay < clock->Step / 2)
            {
                continue;
            }
            if (!Put(impactLine, player.GetAddress(), clock->Now + delay, Impact{ sound.Request }))
            {
                return;
            }
            sound.Silent = 1;
        }
    }

    float SoundTravel::GetLeadIn(const black::ImpactSound& player, const black::ImpactEntry& sound)
    {
        const foundry::GPointer<const black::ImpactCue> cue = player.GetCue(sound);
        if (!cue || !player.Dictionary)
        {
            return 0.f;
        }
        const auto [measured, isNew] = leadIn.try_emplace(cue->Key, 0.f);
        if (!isNew)
        {
            return measured->second;
        }
        std::optional<float> shortest;
        for (const black::SoundSample& variant : player.Dictionary->Find(cue->Key))
        {
            if (variant.Data)
            {
                const float seconds = LeadIn::Measure(variant.Data->GetSamples(), variant.Data->Format.Rate);
                shortest = std::min(shortest.value_or(seconds), seconds);
            }
        }
        measured->second = shortest.value_or(0.f);
        return measured->second;
    }

    bool SoundTravel::Hold(const Blast& blast)
    {
        const black::Camera* const camera = black::Camera::Get();
        if (!camera)
        {
            return false;
        }
        std::uint32_t player = blast.Player.GetAddress();
        if (blast.What == Part::Bass)
        {
            const std::lock_guard lock(mutex);
            player = explosionPlayer.GetAddress();
        }
        return player != 0 && Hold(blastLine, player, blast.Position, camera->Position, blast);
    }

    template <typename Event>
    bool SoundTravel::Hold(Line<Event>& line, std::uint32_t listener, const black::Vector4& from, const black::Vector4& to, const Event& event)
    {
        const float delay = Distance(from, to) / SpeedOfSound;
        const std::lock_guard lock(mutex);
        const std::optional<Clock> clock = Advance();
        return clock && delay >= clock->Step / 2 && Put(line, listener, clock->Now + delay, event);
    }

    template <typename Event>
    bool SoundTravel::Put(Line<Event>& line, std::uint32_t listener, float due, const Event& event)
    {
        if (line.Held.Hold(listener, due, event))
        {
            return true;
        }
        if (!line.Full.test_and_set(std::memory_order_relaxed))
        {
            foundry::Logger::Warn("sound travel: {} line full, capacity {}", line.Name, line.Held.GetCapacity());
        }
        return false;
    }

    template <typename Event>
    void SoundTravel::Release(Line<Event>& line, std::uint32_t listener, std::vector<Event>& due)
    {
        due.clear();
        const std::lock_guard lock(mutex);
        if (line.Held.IsEmpty())
        {
            return;
        }
        if (const std::optional<Clock> clock = Advance())
        {
            line.Held.Release(listener, clock->Now, due);
        }
    }

    void SoundTravel::Deliver(foundry::GPointer<black::WeaponSound> sound)
    {
        thread_local std::vector<Shot> due;
        Release(shotLine, sound.GetAddress(), due);
        if (due.empty())
        {
            return;
        }
        const foundry::GPointer<black::Vector4> position = GetScratch<black::Vector4>();
        for (const Shot& shot : due)
        {
            if (!position || !sound->Claimed || sound->Definition != shot.Definition)
            {
                continue;
            }
            *position = shot.Position;
            const Replay replay;
            black::WeaponSound::Fire(sound, position, shot.Interval);
        }
    }

    void SoundTravel::Deliver(foundry::GPointer<black::AIBrain> brain)
    {
        thread_local std::vector<Noise> due;
        Release(noiseLine, brain.GetAddress(), due);
        if (due.empty())
        {
            return;
        }
        const foundry::GPointer<black::Vector4> position = GetScratch<black::Vector4>();
        for (const Noise& noise : due)
        {
            if (!position || !brain->IsRunning() || brain->Body != noise.Listener)
            {
                continue;
            }
            *position = noise.Position;
            const Replay replay;
            black::Hearing::Register(position, noise.Hearing, noise.Class, noise.Loudness, noise.Maker);
        }
    }

    std::uint32_t SoundTravel::Deliver(foundry::GPointer<black::ImpactSound> player)
    {
        const std::uint32_t first = player->Count;
        thread_local std::vector<Impact> due;
        Release(impactLine, player.GetAddress(), due);
        if (due.empty())
        {
            return first;
        }
        const foundry::GPointer<black::ImpactRequest> request = GetScratch<black::ImpactRequest>();
        if (!request)
        {
            return first;
        }
        for (const Impact& impact : due)
        {
            if (player->Count >= black::ImpactSound::Capacity)
            {
                if (!queueFull.test_and_set(std::memory_order_relaxed))
                {
                    foundry::Logger::Warn("sound travel: impact queue full, capacity {}", black::ImpactSound::Capacity);
                }
                break;
            }
            *request = impact.Request;
            black::ImpactSound::Queue(request, player, NotContesting);
        }
        return first;
    }

    void SoundTravel::Deliver(foundry::GPointer<black::ExplosionSound> player)
    {
        {
            const std::lock_guard lock(mutex);
            explosionPlayer = player;
        }
        thread_local std::vector<Blast> due;
        Release(blastLine, player.GetAddress(), due);
        if (due.empty())
        {
            return;
        }
        const foundry::GPointer<black::Vector4> position = GetScratch<black::Vector4>();
        if (!position)
        {
            return;
        }
        for (const Blast& blast : due)
        {
            *position = blast.Position;
            const Replay replay;
            switch (blast.What)
            {
            case Part::Announced:
                black::ExplosionSound::Announce(blast.Kind, player, position);
                break;
            case Part::Requested:
                black::ExplosionSound::Request(blast.Kind, position, player);
                break;
            case Part::Bass:
                black::ExplosionSound::Bass(position, blast.Level);
                break;
            }
        }
    }

    std::optional<SoundTravel::Clock> SoundTravel::Advance()
    {
        const black::World* const level = black::World::Get();
        if (!level || level != world || level->Timer.Time < last)
        {
            shotLine.Held.Clear();
            noiseLine.Held.Clear();
            impactLine.Held.Clear();
            blastLine.Held.Clear();
            burstDelay.clear();
            leadIn.clear();
        }
        world = level;
        if (!level)
        {
            return std::nullopt;
        }
        last = level->Timer.Time;
        shotLine.Held.Drop(last - Stale);
        noiseLine.Held.Drop(last - Stale);
        impactLine.Held.Drop(last - Stale);
        blastLine.Held.Drop(last - Stale);
        return Clock{ last, level->Timer.Delta };
    }
}
