#include <gameplay/InsaneRun.hpp>

#include <foundry/GAllocator.hpp>
#include <foundry/Logger.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/ui/PageEvents.hpp>
#include <foundry/ui/options/NativeOption.hpp>
#include <foundry/ui/screens/DifficultyScene.hpp>
#include <foundry/ui/screens/MissionSelectScene.hpp>
#include <foundry/ui/screens/TitleMenuScene.hpp>

#include <bjit/hook/Manager.hpp>

#include <tuple>

namespace gameplay
{
    namespace
    {
        using bjit::guest::Register;
        namespace screens = foundry::ui::screens;

        /// Sites, by what each is.
        enum Site : std::size_t
        {
            StartCheck,    ///< StartLevel's branch on the difficulty's Unlocked, ECX the mission.
            StartGo,       ///< Where StartLevel goes on to start the mission.
            StartRefuse,   ///< Where StartLevel returns for a locked difficulty.
            RecordEntry,   ///< The mission's record past computing its entry in EBP.
            RecordUnlocks, ///< The record's unlocks and rewards.
            RecordTotals,  ///< The record's career totals and best result, after the unlocks.
            ResultsEntry,  ///< SetupResults past computing the entry it reports in EBP.
            Count,
        };

        /// @return Whether the game's difficulty is Black Ops.
        bool IsBlackOps() noexcept
        {
            const black::Game* const game = black::Game::Get();
            return game && game->Difficulty == static_cast<std::uint32_t>(black::Difficulty::BlackOps);
        }

        /// @param movie A front end page.
        /// @return Whether the front end has left the mission: the map, the difficulty page or a title menu.
        bool EndsRun(std::string_view movie) noexcept
        {
            return movie == screens::MissionSelectScene::Movie || movie == screens::DifficultyScene::Movie || movie == screens::TitleMenuScene::ContinueMovie ||
                   movie == screens::TitleMenuScene::NewProfileMovie;
        }
    }

    /// @note StartLevel (0x124CF0) compares the entry's Unlocked with 1, pops EDI and branches to its return at
    ///       0x124ED0; it goes on at 0x124D3C. The mission's record (0x1FC5D0, stdcall, the profile at [ESP+0x30])
    ///       computes its entry into EBP at 0x1FC698; its unlocks and rewards run from 0x1FC8A1 to 0x1FC9A4, where
    ///       it reloads the profile into ESI for the career totals. SetupResults (0x11F120) computes its entry at
    ///       0x11F1BC.
    constinit const std::array<foundry::game::CodeSite, 7> InsaneRun::Sites = { {
        { { 0x00124D36 }, "0F 85 ? ? ? ? C7 05 ? ? ? ? 00 00 00 00" },
        { { 0x00124D3C }, "C7 05 ? ? ? ? 00 00 00 00 0F B6 8A" },
        { { 0x00124ED0 }, "5E C3" },
        { { 0x001FC69C }, "8B 07 66 8B 48 1E 66 03 48 1C 66 3B" },
        { { 0x001FC8A1 }, "83 FF FF 0F 84 ? ? ? ? 80 FB 08 73 ? 8B 74" },
        { { 0x001FC9A4 }, "8B 74 24 30 8A 86 2C 05 00 00" },
        { { 0x0011F1C2 }, "BF ? ? ? ? B9 08 00 00 00 33 C0 F3 A6" },
    } };

    static_assert(Site::Count == std::tuple_size_v<decltype(InsaneRun::Sites)>);

    InsaneRun::InsaneRun(foundry::HookGroup& hooks, InsaneProgress& insane) :
        progress(insane)
    {
        hooks.HookInstruction(Sites[StartCheck].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            if (!chosen)
            {
                // A game difficulty's choice: its own run.
                SetActive(std::nullopt);
                lastInsane = false;
                return;
            }
            const std::size_t asked = *chosen;
            chosen.reset();
            const std::size_t mission = cpu.GetRegister(Register::ECX) & 0xFFu;
            const black::CampaignProgress* const live = black::CampaignProgress::Get();
            if (IsBlackOps() && mission == asked && live && IsInsaneOpen(*live, mission) && progress.GetLive())
            {
                SetActive(mission);
                lastInsane = true;
                foundry::Logger::Info("insane: start mission={}", mission);
                cpu.ContinueAt(Sites[StartGo].Address);
            }
            else
            {
                SetActive(std::nullopt);
                foundry::Logger::Warn("insane: start refused mission={} asked={}", mission, asked);
                cpu.ContinueAt(Sites[StartRefuse].Address);
            }
        });
        hooks.HookInstruction(Sites[RecordEntry].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            auto& entry = cpu.GetRegister(Register::EBP);
            constexpr std::uint32_t Profile = 0x30 / 4;
            if (IsRunEntry(entry) && cpu.GetStackValue(Profile) == black::CampaignProgress::Live.GetAddress())
            {
                if (const auto insaneEntry = GetInsaneEntry())
                {
                    entry = insaneEntry;
                }
            }
        });
        hooks.HookInstruction(Sites[RecordUnlocks].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const auto missions = progress.GetLive();
            const auto entry = cpu.GetRegister(Register::EBP);
            if ((practice && temporary && entry == temporary.GetAddress()) ||
                (missions && entry >= missions.GetAddress() && entry < missions.GetAddress() + sizeof(InsaneMissions)))
            {
                // Leave BLACK's unlocks alone. Weapon finishes use the separate Insane progress.
                cpu.ContinueAt(Sites[RecordTotals].Address);
            }
        });
        hooks.HookInstruction(Sites[ResultsEntry].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            auto& entry = cpu.GetRegister(Register::EBP);
            if (IsRunEntry(entry))
            {
                if (const auto insaneEntry = GetInsaneEntry())
                {
                    entry = insaneEntry;
                }
            }
        });
        opened = foundry::GetRuntime().GetEvents().Subscribe<foundry::ui::PageSceneOpened>([this](foundry::ui::PageSceneOpened& page)
        {
            chosen.reset();
            if (active && EndsRun(page.Movie))
            {
                foundry::Logger::Info("insane: end mission={}", *active);
                SetActive(std::nullopt);
            }
        });
    }

    bool InsaneRun::Choose(std::size_t mission)
    {
        chosen = mission;
        if (!foundry::ui::options::NativeOption::Queue("SelectedDifficulty", static_cast<int>(black::Difficulty::BlackOps)))
        {
            chosen.reset();
            return false;
        }
        return true;
    }

    void InsaneRun::Join(std::uint8_t level, bool insane)
    {
        chosen.reset();
        SetActive(std::nullopt);
        lastInsane = false;
        const auto* levels = black::Mission::Levels.Get();
        if (!insane || !levels || !IsBlackOps())
            return;
        for (std::size_t mission = 0; mission < black::Mission::Count; ++mission)
        {
            if (levels[mission] != level)
                continue;
            const auto* profile = black::CampaignProgress::Get();
            const bool eligible = profile && IsInsaneOpen(*profile, mission) && progress.GetLive();
            if (!eligible)
            {
                if (!temporary)
                    temporary = foundry::GAllocator::Allocate<black::MissionProgress>();
                if (!temporary)
                {
                    foundry::Logger::Warn("insane: cannot reserve guest results");
                    return;
                }
                *temporary = UnplayedMissions()[mission];
            }
            SetActive(mission);
            practice = !eligible;
            lastInsane = true;
            foundry::Logger::Info("insane: joined mission={} recording={}", mission, eligible);
            return;
        }
    }

    bool InsaneRun::IsActive() const noexcept
    {
        return playing.load(std::memory_order_relaxed) && IsBlackOps();
    }

    void InsaneRun::SetActive(std::optional<std::size_t> mission) noexcept
    {
        practice = false;
        if (mission)
            ++launch;
        active = mission;
        playing.store(mission.has_value(), std::memory_order_relaxed);
    }

    bool InsaneRun::IsRunEntry(bjit::guest::Address entry) const noexcept
    {
        const black::CampaignProgress* const live = black::CampaignProgress::Get();
        return active && IsBlackOps() && live && entry == bjit::guest::ToAddress(&live->Missions[static_cast<std::size_t>(black::Difficulty::BlackOps)][*active]);
    }

    bjit::guest::Address InsaneRun::GetInsaneEntry()
    {
        if (practice)
            return temporary.GetAddress();
        const auto missions = progress.GetLive();
        return active && missions ? bjit::guest::ToAddress(&(*missions)[*active]) : 0;
    }
}
