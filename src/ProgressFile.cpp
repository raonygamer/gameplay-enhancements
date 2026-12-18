#include <gameplay/ProgressFile.hpp>

namespace gameplay
{
    ProgressFile ProgressFile::Make(const InsaneSlots& slots) noexcept
    {
        ProgressFile file = {};
        file.Tag = Magic;
        file.Format = Version;
        file.Slots = slots;
        return file;
    }

    std::optional<InsaneSlots> ProgressFile::Read() const noexcept
    {
        if (Tag != Magic || Format != Version)
        {
            return std::nullopt;
        }
        return Slots;
    }

    InsaneMissions UnplayedMissions() noexcept
    {
        // Value-initialized, so zeroed as the reset zeroes each entry's eight dwords, then marked unplayed.
        InsaneMissions missions = {};
        for (auto& mission : missions)
        {
            mission.Result = black::MissionResult::Unplayed;
        }
        return missions;
    }
}
