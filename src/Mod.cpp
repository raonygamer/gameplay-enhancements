#include <gameplay/AirAbsorption.hpp>
#include <gameplay/InsaneMenu.hpp>
#include <gameplay/InsaneProgress.hpp>
#include <gameplay/InsaneRun.hpp>
#include <gameplay/ProgressSave.hpp>
#include <gameplay/ProjectileSpeed.hpp>
#include <gameplay/ProjectileTable.hpp>
#include <gameplay/SoundTravel.hpp>

#include <foundry/Logger.hpp>
#include <foundry/Mod.hpp>
#include <foundry/black/AI.hpp>
#include <foundry/black/Camera.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/Profile.hpp>
#include <foundry/black/Sound.hpp>
#include <foundry/game/CodeSearch.hpp>
#include <foundry/game/CodeSite.hpp>

#include <memory>
#include <optional>
#include <utility>

namespace gameplay
{
    namespace
    {
        /// INSANE: its progress, its file, its run and its pages.
        struct Insane
        {
            /// Installs INSANE's hooks and subscriptions; the caller verified their sites.
            ///
            /// @param context Borrowed bFoundry configuration and hooks.
            explicit Insane(foundry::ModContext& context) :
                progress(context.Hooks),
                save(context.Hooks, progress),
                run(context.Hooks, progress),
                menu(context, progress, run)
            {
            }

            InsaneProgress progress; ///< Live and saved INSANE missions.
            ProgressSave save;       ///< The progress file beside the profile save's.
            InsaneRun run;           ///< Missions played on INSANE.
            InsaneMenu menu;         ///< INSANE on the front end's pages.
        };

        /// @param code Search over the loaded title image.
        /// @return Whether INSANE's game symbols and every instruction it hooks are where Gameplay+ expects them.
        bool IsInsaneSupported(const foundry::game::CodeSearch& code)
        {
            if (!black::CampaignProgress::Live || !black::Completion::Weights || !black::Completion::RankScale || !black::Game::Current || !black::Mission::Levels || !black::ProfileManager::Current || !black::ProfileManager::Sign ||
                !black::ProfileManager::Verify)
            {
                foundry::Logger::Error("insane: game symbols unresolved");
                return false;
            }
            return foundry::game::Present(code, "insane progress", InsaneProgress::Sites) && foundry::game::Present(code, "insane file", ProgressSave::Sites) &&
                   foundry::game::Present(code, "insane run", InsaneRun::Sites);
        }

        /// @param code Search over the loaded title image.
        /// @return Whether the sounds that travel, the hearing, the brains' thoughts, the level's clock and the
        ///         camera are where Gameplay+ expects them.
        bool IsSoundTravelSupported(const foundry::game::CodeSearch& code)
        {
            if (!black::WeaponSound::Fire || !black::WeaponSound::Update || !black::ImpactSound::Queue || !black::ImpactSound::Play || !black::ExplosionSound::Announce || !black::ExplosionSound::Request ||
                !black::ExplosionSound::Start || !black::ExplosionSound::Schedule || !black::ExplosionSound::Bass || !black::Hearing::Register || !black::AIBrain::Think || !black::World::Current || !black::Camera::Current)
            {
                foundry::Logger::Error("sound travel: game symbols unresolved");
                return false;
            }
            return true;
        }

        /// A mod lifetime owns each feature whose game code is where Gameplay+ expects it, each on its own.
        class Gameplay
        {
        public:
            /// Installs each feature the game supports.
            ///
            /// @param context Borrowed bFoundry configuration and hooks.
            /// @param code Search over the loaded title image.
            Gameplay(foundry::ModContext& context, const foundry::game::CodeSearch& code)
            {
                if (IsInsaneSupported(code))
                {
                    insane.emplace(context);
                }
                if (foundry::game::Present(code, "projectile speeds", ProjectileSpeed::Sites))
                {
                    if (auto table = ProjectileTable::Read(context.Directory / ProjectileTable::Asset))
                    {
                        projectiles.emplace(context.Hooks, std::move(*table));
                    }
                    else
                    {
                        foundry::Logger::Error("ballistics: {} unusable: {}", ProjectileTable::Asset, table.error());
                    }
                }
                if (IsSoundTravelSupported(code))
                {
                    sound.emplace(context.Hooks);
                }
                if (context.Runner.Mixer && foundry::game::Present(code, "air absorption", AirAbsorption::Sites))
                {
                    air.emplace(context.Hooks, *context.Runner.Mixer, Air{});
                }
            }

            /// @return Whether any feature is installed.
            bool IsActive() const noexcept
            {
                return insane.has_value() || projectiles.has_value() || sound.has_value() || air.has_value();
            }

        private:
            std::optional<Insane> insane;               ///< INSANE, where its code matches.
            std::optional<ProjectileSpeed> projectiles; ///< Projectile speeds, where their code matches and the table reads.
            std::optional<SoundTravel> sound;           ///< Sounds heard once they travelled, where their code matches.
            std::optional<AirAbsorption> air;           ///< The air's absorption of placed voices, where their code matches.
        };

        /// Exists between the loader's Start and Stop callbacks.
        std::unique_ptr<Gameplay> Active;

        /// @param context Loader-owned services.
        /// @return Whether the module started with at least one feature.
        bool Start(foundry::ModContext& context)
        {
            if (context.Runner.Version != runner::Context::CurrentVersion || !context.Runner.Machine || Active)
            {
                return false;
            }
            foundry::Mod::Initialize(context);
            try
            {
                auto gameplay = std::make_unique<Gameplay>(context, foundry::game::CodeSearch(*context.Runner.Machine));
                if (!gameplay->IsActive())
                {
                    return false;
                }
                Active = std::move(gameplay);
                return true;
            }
            catch (const std::exception& error)
            {
                foundry::Logger::Error("Startup failed: {}", error.what());
                return false;
            }
        }

        /// Ends the subscriptions; the hooks go with the mod's hook group.
        void Stop()
        {
            Active.reset();
        }
    }
}

/// @param version bFoundry mod ABI requested by the loader.
/// @return This library's callback table, or null for an incompatible loader.
FOUNDRY_EXPORT const foundry::ModModule* FoundryQueryMod(std::uint32_t version)
{
    static constexpr foundry::ModModule Module = { foundry::ModABIVersion, sizeof(foundry::ModModule), &gameplay::Start, &gameplay::Stop };
    return version == Module.Version ? &Module : nullptr;
}
