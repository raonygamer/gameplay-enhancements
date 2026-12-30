#include <gameplay/network/SoldierLean.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay::network
{
    SoldierLean SoldierLean::Make(std::uint64_t character, const black::Vector3& offset) noexcept
    {
        constexpr float Scale = 127.f / LeanPose::Reach;
        if (!(offset[0] * offset[0] + offset[2] * offset[2] <= LeanPose::Reach * LeanPose::Reach + .00001f))
            return {};
        return { character, static_cast<std::int8_t>(std::round(offset[0] * Scale)), static_cast<std::int8_t>(std::round(offset[2] * Scale)) };
    }

    bool SoldierLean::IsValid() const noexcept
    {
        // Rounding both components of a diagonal may add less than one radial step.
        return Character && X * X + Z * Z < 128 * 128;
    }

    bool LeanBatch::WritePayload(Writer& writer) const
    {
        if (!Ticket || !Serial || !Count || Count > Limit || !writer.Write(Ticket) || !writer.Write(Serial) || !writer.Write(Count))
            return false;
        for (unsigned i = 0; i < Count; ++i)
        {
            const auto& sample = Entries[i];
            if (!sample.IsValid() || !writer.Write(sample.Character) || !writer.Write(sample.X) || !writer.Write(sample.Z))
                return false;
        }
        return true;
    }

    bool LeanBatch::ReadPayload(Reader& reader)
    {
        if (!reader.Read(Ticket) || !reader.Read(Serial) || !reader.Read(Count) || !Ticket || !Serial || !Count || Count > Limit)
            return false;
        for (unsigned i = 0; i < Count; ++i)
        {
            auto& sample = Entries[i];
            if (!reader.Read(sample.Character) || !reader.Read(sample.X) || !reader.Read(sample.Z) || !sample.IsValid())
                return false;
        }
        return true;
    }

    black::Vector3 RemotePoseTable::Step(std::size_t slot, std::uint64_t character, float delta, Clock::time_point now)
    {
        if (slot >= slots.size())
        {
            if (!character)
                return {};
            slots.resize(slot + 1);
        }
        auto& track = slots[slot];
        if (track.Last.Character != character)
        {
            track = {};
            track.Last.Character = character;
        }
        if (!track.Serial)
            return {};
        const float scale = now < track.Expires ? LeanPose::Reach / 127.f : 0.f;
        const black::Vector3 target = { track.Last.X * scale, 0.f, track.Last.Z * scale };
        if (track.Display == target || !(delta > 0.f))
            return track.Display;
        const float x = target[0] - track.Display[0];
        const float z = target[2] - track.Display[2];
        const float distance = std::sqrt(x * x + z * z);
        const float travel = delta * LeanPose::Reach / .085f;
        if (distance <= travel)
            track.Display = target;
        else
        {
            track.Display[0] += x * (travel / distance);
            track.Display[2] += z * (travel / distance);
        }
        return track.Display;
    }

    void RemotePoseTable::Receive(const LeanBatch& batch, Clock::time_point now) noexcept
    {
        if (!batch.Serial || batch.Count > batch.Limit)
            return;
        for (unsigned i = 0; i < batch.Count; ++i)
        {
            const auto sample = batch.Entries[i];
            if (!sample.IsValid())
                continue;
            for (auto& track : slots)
            {
                if (sample.Character != track.Last.Character)
                    continue;
                const auto advance = batch.Serial - track.Serial;
                if (!track.Serial || (advance && advance < 0x80000000u))
                {
                    track.Serial = batch.Serial;
                    track.Last = sample;
                    track.Expires = now + 4 * Interval;
                }
            }
        }
    }

    void RemotePoseTable::Reset() noexcept
    {
        slots.clear();
    }
}
