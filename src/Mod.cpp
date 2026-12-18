#include <gameplay/InsaneMenu.hpp>
#include <gameplay/InsaneProgress.hpp>
#include <gameplay/InsaneRun.hpp>
#include <gameplay/ProgressSave.hpp>
#include <gameplay/black/Campaign.hpp>

#include <foundry/Logger.hpp>
#include <foundry/Mod.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/Profile.hpp>
#include <foundry/game/CodeSearch.hpp>
#include <foundry/game/CodeSite.hpp>

#include <memory>

namespace gameplay
{
    namespace
    {
        /// A mod lifetime owns INSANE's progress, its file, its run and its pages.
        class Gameplay
        {
        public:
            /// Installs every hook and subscription; the caller verified their sites.
            ///
            /// @param context Borrowed bFoundry configuration and hooks.
            explicit Gameplay(foundry::ModContext& context) :
                progress(context.Hooks),
                save(context.Hooks, progress),
                run(context.Hooks, progress),
                menu(context, progress, run)
            {
            }

        private:
            InsaneProgress progress; ///< Live and saved INSANE missions.
            ProgressSave save;       ///< The progress file beside the profile save's.
            InsaneRun run;           ///< Missions played on INSANE.
            InsaneMenu menu;         ///< INSANE on the front end's pages.
        };

        /// Exists between the loader's Start and Stop callbacks.
        std::unique_ptr<Gameplay> Active;

        /// @param code Search over the loaded title image.
        /// @return Whether the game's symbols and every hooked instruction are where Gameplay+ expects them.
        bool IsSupported(const foundry::game::CodeSearch& code)
        {
            if (!black::ResolveCampaign(code) || !black::Game::Current || !black::Mission::Levels || !black::ProfileManager::Current || !black::ProfileManager::Sign ||
                !black::ProfileManager::Verify)
            {
                foundry::Logger::Error("insane: game symbols unresolved");
                return false;
            }
            return foundry::game::Present(code, "insane progress", InsaneProgress::Sites) && foundry::game::Present(code, "insane file", ProgressSave::Sites) &&
                   foundry::game::Present(code, "insane run", InsaneRun::Sites);
        }

        /// @param context Loader-owned services.
        /// @return Whether the module started successfully.
        bool Start(foundry::ModContext& context)
        {
            if (context.Runner.Version != runner::Context::CurrentVersion || !context.Runner.Machine || Active)
            {
                return false;
            }
            foundry::Mod::Initialize(context);
            try
            {
                if (!IsSupported(foundry::game::CodeSearch(*context.Runner.Machine)))
                {
                    return false;
                }
                Active = std::make_unique<Gameplay>(context);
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
