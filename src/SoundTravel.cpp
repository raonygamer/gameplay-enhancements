#include <gameplay/SoundTravel.hpp>

#include <foundry/GAllocator.hpp>
#include <foundry/Logger.hpp>
#include <foundry/black/Camera.hpp>

#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

namespace gameplay
{
    namespace
    {
        /// Set on a thread while it replays a held shot, so that the replay reaches the game as fired.
        thread_local bool Replaying = false;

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

        /// The thread's own place in the game's memory for the position a replayed shot passes by address.
        ///
        /// @return A 16-byte aligned position, or null if the game's heap has no room.
        /// @note Aligned within its block, as the shot's signal reads it with movaps (0x13FC30). Kept for the
        ///       title's lifetime: the mod stops only with the title.
        foundry::GPointer<black::Vector4> GetReplayPosition()
        {
            constexpr std::uint32_t Alignment = 16;
            thread_local foundry::GPointer<black::Vector4> position;
            if (!position)
            {
                const foundry::GPointer<void> block = foundry::GAllocator::Allocate(sizeof(black::Vector4) + Alignment - 1);
                if (block)
                {
                    position = foundry::GPointer<black::Vector4>((block.GetAddress() + Alignment - 1) & ~(Alignment - 1));
                }
            }
            return position;
        }

        /// Logs a full line once.
        ///
        /// @param logged Set once logged.
        /// @param line The line's name.
        /// @param capacity The most it holds.
        void ReportFull(std::atomic_flag& logged, std::string_view line, std::size_t capacity)
        {
            if (!logged.test_and_set(std::memory_order_relaxed))
            {
                foundry::Logger::Warn("sound travel: {} line full, capacity {}", line, capacity);
            }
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
        hooks.HookFunction(black::Hearing::Hear, [this](auto& original, foundry::GPointer<black::Hearing> hearing, foundry::GPointer<black::Character> shooter, foundry::GPointer<const black::Vector4> position, float distanceSquared)
        {
            if (Replaying || !hearing || !shooter || !position || !Hold(hearing, shooter, *position, distanceSquared))
            {
                original(hearing, shooter, position, distanceSquared);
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
        const bool holding = shotLine.GetLastDue(listener).has_value();
        const auto started = burstDelay.find(listener);
        float delay = 0.f;
        if ((holding || sound->IsLooping()) && started != burstDelay.end())
        {
            delay = started->second;
        }
        else
        {
            delay = Distance(position, camera->Position) / SpeedOfSound;
            burstDelay.insert_or_assign(listener, delay);
        }
        if (!holding && delay < clock->Step / 2)
        {
            return false;
        }
        if (!shotLine.Hold(listener, clock->Now + delay, { sound->Definition, position, interval }))
        {
            ReportFull(shotLineFull, "shot", shotLine.GetCapacity());
            return false;
        }
        return true;
    }

    bool SoundTravel::Hold(foundry::GPointer<black::Hearing> hearing, foundry::GPointer<black::Character> shooter, const black::Vector4& position, float distanceSquared)
    {
        const foundry::GPointer<black::AIBrain> brain = hearing->Brain;
        if (!brain)
        {
            return false;
        }
        const std::lock_guard lock(mutex);
        const std::optional<Clock> clock = Advance();
        if (!clock)
        {
            return false;
        }
        const std::uint32_t listener = brain.GetAddress();
        const float delay = std::sqrt(std::max(distanceSquared, 0.f)) / SpeedOfSound;
        if (!noiseLine.GetLastDue(listener) && delay < clock->Step / 2)
        {
            return false;
        }
        if (!noiseLine.Hold(listener, clock->Now + delay, { hearing, brain->Body, shooter, shooter->TargetID, position, distanceSquared }))
        {
            ReportFull(noiseLineFull, "noise", noiseLine.GetCapacity());
            return false;
        }
        return true;
    }

    void SoundTravel::Deliver(foundry::GPointer<black::WeaponSound> sound)
    {
        thread_local std::vector<Shot> due;
        due.clear();
        {
            const std::lock_guard lock(mutex);
            if (shotLine.IsEmpty())
            {
                return;
            }
            if (const std::optional<Clock> clock = Advance())
            {
                shotLine.Release(sound.GetAddress(), clock->Now, due);
            }
        }
        if (due.empty())
        {
            return;
        }
        const foundry::GPointer<black::Vector4> position = GetReplayPosition();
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
        due.clear();
        {
            const std::lock_guard lock(mutex);
            if (noiseLine.IsEmpty())
            {
                return;
            }
            if (const std::optional<Clock> clock = Advance())
            {
                noiseLine.Release(brain.GetAddress(), clock->Now, due);
            }
        }
        if (due.empty())
        {
            return;
        }
        const foundry::GPointer<black::Vector4> position = GetReplayPosition();
        for (const Noise& noise : due)
        {
            const black::Character* const shooter = noise.Shooter.Get();
            if (!position || !brain->IsRunning() || brain->Body != noise.Listener || shooter->LifeState != black::Character::Alive || shooter->TargetID != noise.ShooterID ||
                !shooter->Weapon)
            {
                continue;
            }
            *position = noise.Position;
            const Replay replay;
            black::Hearing::Hear(noise.Hearing, noise.Shooter, position, noise.DistanceSquared);
        }
    }

    std::optional<SoundTravel::Clock> SoundTravel::Advance()
    {
        const black::World* const level = black::World::Get();
        if (!level || level != world || level->Timer.Time < last)
        {
            shotLine.Clear();
            noiseLine.Clear();
            burstDelay.clear();
        }
        world = level;
        if (!level)
        {
            return std::nullopt;
        }
        last = level->Timer.Time;
        if (!shotLine.IsEmpty())
        {
            shotLine.Drop(last - Stale);
        }
        if (!noiseLine.IsEmpty())
        {
            noiseLine.Drop(last - Stale);
        }
        return Clock{ last, level->Timer.Delta };
    }
}
