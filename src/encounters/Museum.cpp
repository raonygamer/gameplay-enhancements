#include <gameplay/encounters/Museum.hpp>

#include <foundry/GPointer.hpp>

#include <algorithm>
#include <bit>
#include <span>

namespace gameplay::encounters
{
    bool Museum::Install(black::StageScript& script)
    {
        using foundry::GPointer;
        if (!script.Records || !script.Count || script.Count > Records || !script.Spawns || script.Spawns > script.Count)
            return false;
        const std::span records(GPointer<const black::ScriptRecord>(script.Records).Get(), script.Count);
        const auto relay = std::ranges::find(records, Breach, &black::ScriptRecord::Key);
        if (relay == records.end() || relay->Kind != black::TimerRecord::Kind || !relay->Payload)
            return false;
        const GPointer<const black::TimerRecord> timer(static_cast<std::uint32_t>(relay->Payload));
        if (!timer->Links || timer->LinkCount != Targets)
            return false;
        const std::span links(GPointer<const Key>(timer->Links).Get(), Targets);
        std::array<const black::SpawnRecord*, Wave.size()> origins = {};
        for (std::size_t i = 0; i < Wave.size(); ++i)
        {
            const auto& arrival = Wave[i];
            const Key source = { arrival.Entrance, District };
            const auto found = std::ranges::find(records, source, &black::ScriptRecord::Key);
            if (found == records.end() || found->Kind != 3 || !found->Payload || !std::ranges::contains(links, source) ||
                std::ranges::contains(records, arrival.ID, &black::ScriptRecord::Key))
                return false;
            origins[i] = GPointer<const black::SpawnRecord>(static_cast<std::uint32_t>(found->Payload)).Get();
        }

        // The original three deaths unlock other scripts. None of the new entrants should advance them again.
        std::ranges::copy(records, Table.begin());
        std::ranges::copy(links, Links.begin());
        for (std::size_t i = 0; i < Wave.size(); ++i)
        {
            const auto& arrival = Wave[i];
            auto& point = Points[i];
            point = *origins[i];
            point.Links = 0;
            point.LinkCount = 0;
            point.Placement[0] += arrival.X;
            point.Placement[2] += arrival.Z;
            point.Class = static_cast<std::uint8_t>(arrival.Kind - 3);
            point.Delay = arrival.Delay;
            point.Weapon = { static_cast<std::uint32_t>(arrival.Weapon), static_cast<std::uint32_t>(arrival.Weapon >> 32) };
            point.Enabled = 0;
            point.Count = 1;
            Table[script.Count + i] = { arrival.Kind, std::bit_cast<std::int32_t>(GPointer<black::SpawnRecord>::Of(&point).GetAddress()), arrival.ID };
            Links[Targets + i] = arrival.ID;
        }
        Timer = *timer;
        Timer.Links = GPointer<Key>::Of(Links.data()).GetAddress();
        Timer.LinkCount = static_cast<std::uint32_t>(Links.size());
        Table[relay - records.begin()].Payload = std::bit_cast<std::int32_t>(GPointer<black::TimerRecord>::Of(&Timer).GetAddress());
        script.Records = GPointer<black::ScriptRecord>::Of(Table.data()).GetAddress();
        script.Count += Wave.size();
        script.Spawns += Wave.size();
        return true;
    }
}
