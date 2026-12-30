#include <gameplay/encounters/Museum.hpp>

#include <algorithm>

namespace gameplay::encounters
{
    std::expected<void, std::string_view> Museum::Install(foundry::script::UnitScript& script)
    {
        using namespace foundry::script;
        const auto* window = script.GetSpawn(Window);
        if (!script.GetTimer(Breach) || !window || window->Class != 0)
            return std::unexpected("missing breach timer or window");
        const auto links = script.GetLinks(Breach);
        std::array<Addition<black::SpawnRecord>, Wave.size()> spawns = {};
        std::array<Link, Wave.size()> edges = {};
        for (std::size_t i = 0; i < Wave.size(); ++i)
        {
            const auto& arrival = Wave[i];
            const Key source = { arrival.Entrance, District };
            const auto* original = script.GetSpawn(source);
            if (!original || original->Class != 0 || original->Enabled || original->Mode || original->Tag || original->Count != 1 ||
                !(original->Difficulties & 4) || !std::ranges::contains(links, source))
                return std::unexpected("missing museum entrance");

            // The three original deaths advance the mission. Never repeat their outputs.
            auto point = *original;
            point.Links = 0;
            point.LinkCount = 0;
            point.Placement[0] += arrival.X;
            point.Placement[2] += arrival.Z;
            point.Class = static_cast<std::uint8_t>(arrival.Kind - black::SpawnRecord::FirstEnemy);
            point.Delay = arrival.Delay;
            point.Weapon = { static_cast<std::uint32_t>(arrival.Weapon), static_cast<std::uint32_t>(arrival.Weapon >> 32) };
            point.Enabled = 0;
            point.Count = 1;
            spawns[i] = { arrival.ID, point };
            edges[i] = { Breach, arrival.ID };
        }
        return script.Apply({ .Spawns = spawns, .Links = edges });
    }
}
