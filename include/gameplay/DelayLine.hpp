#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <vector>

namespace gameplay
{
    /// Events held back until their time, each for the listener it reaches, and released to that listener in the
    /// order they were held.
    ///
    /// It holds at most the capacity it was made with, and allocates nothing after it is made.
    ///
    /// @tparam Event What it holds, copied in and out.
    /// @note Not synchronized: its owner serializes the calls.
    template <typename Event>
    class DelayLine
    {
    public:
        /// Reserves room for the events.
        ///
        /// @param capacity The most events it holds at once.
        explicit DelayLine(std::size_t capacity) :
            limit(capacity)
        {
            held.reserve(capacity);
        }

        /// Holds an event for a listener until a time, or until the listener's last held event if that is due
        /// later, so that no event reaches a listener before one held for it earlier.
        ///
        /// @param listener Who the event is for.
        /// @param due When the event is due.
        /// @param event What to hold.
        /// @return The time it holds the event until, or nothing if it is full, when it holds nothing.
        std::optional<float> Hold(std::uint32_t listener, float due, const Event& event)
        {
            if (held.size() >= limit)
            {
                return std::nullopt;
            }
            const float at = std::max(due, GetLastDue(listener).value_or(due));
            held.push_back({ listener, at, event });
            return at;
        }

        /// @param listener Who the events are for.
        /// @return When the last event held for the listener is due, or nothing for none.
        std::optional<float> GetLastDue(std::uint32_t listener) const noexcept
        {
            const auto last = std::ranges::find(held | std::views::reverse, listener, &Entry::Listener);
            return last == held.rend() ? std::nullopt : std::optional<float>(last->Due);
        }

        /// Moves a listener's events due by a time to the end of a list, in the order they were held.
        ///
        /// @param listener Who the events are for.
        /// @param now The time.
        /// @param released The list to append them to.
        void Release(std::uint32_t listener, float now, std::vector<Event>& released)
        {
            std::size_t kept = 0;
            for (std::size_t index = 0; index < held.size(); ++index)
            {
                if (held[index].Listener == listener && held[index].Due <= now)
                {
                    released.push_back(held[index].Held);
                }
                else
                {
                    if (kept != index)
                    {
                        held[kept] = held[index];
                    }
                    ++kept;
                }
            }
            held.erase(held.begin() + static_cast<std::ptrdiff_t>(kept), held.end());
        }

        /// Drops the events due before a time, as those of listeners that stopped taking them.
        ///
        /// @param before The time.
        /// @return How many it dropped.
        std::size_t Drop(float before) noexcept
        {
            return std::erase_if(held, [before](const Entry& entry)
            {
                return entry.Due < before;
            });
        }

        /// Drops every event.
        void Clear() noexcept
        {
            held.clear();
        }

        /// @return Whether it holds no event.
        bool IsEmpty() const noexcept
        {
            return held.empty();
        }

        /// @return How many events it holds.
        std::size_t GetCount() const noexcept
        {
            return held.size();
        }

        /// @return The most events it holds at once.
        std::size_t GetCapacity() const noexcept
        {
            return limit;
        }

    private:
        /// One event and who and when it is for.
        struct Entry
        {
            std::uint32_t Listener; ///< Who it is for.
            float Due;              ///< When it is released.
            Event Held;             ///< The event.
        };

        std::vector<Entry> held; ///< The events, in the order they were held.
        std::size_t limit;       ///< The most events it holds at once.
    };
}
