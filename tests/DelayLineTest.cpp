#include <gameplay/DelayLine.hpp>

#include <cstdint>
#include <cstdio>
#include <vector>

namespace
{
    int failures = 0;

    /// @param passed Whether the check held.
    /// @param what What was checked.
    void Check(bool passed, const char* what)
    {
        if (!passed)
        {
            std::fprintf(stderr, "FAIL: %s\n", what);
            ++failures;
        }
    }

    /// One listener and one other.
    constexpr std::uint32_t First = 0x1000;
    constexpr std::uint32_t Second = 0x2000;
}

/// @return The number of failed checks.
int main()
{
    gameplay::DelayLine<int> line(4);
    Check(line.IsEmpty() && line.GetCapacity() == 4, "a new line holds nothing");
    Check(!line.GetLastDue(First), "a new line has nothing due");

    Check(line.Hold(First, 1.f, 10) == 1.f, "an event is held until its time");
    Check(line.Hold(Second, 0.5f, 20) == 0.5f, "another listener's event keeps its own time");
    Check(line.Hold(First, 0.8f, 11) == 1.f, "an event waits for the listener's earlier one");
    Check(line.GetLastDue(First) == 1.f && line.GetLastDue(Second) == 0.5f, "each listener's last time");

    std::vector<int> released;
    line.Release(First, 0.9f, released);
    Check(released.empty() && line.GetCount() == 3, "nothing is released before its time");
    line.Release(Second, 0.9f, released);
    Check(released == std::vector<int>{ 20 } && line.GetCount() == 2, "only the listener's due events are released");
    released.clear();
    line.Release(First, 1.f, released);
    Check(released == std::vector<int>{ 10, 11 } && line.IsEmpty(), "a listener's events come in the order held");

    released.clear();
    Check(line.Hold(First, 2.f, 30) && line.Hold(First, 3.f, 31) && line.Hold(Second, 2.5f, 40) && line.Hold(Second, 4.f, 41), "the line fills");
    Check(!line.Hold(First, 5.f, 32) && line.GetCount() == 4, "a full line holds nothing more");
    line.Release(First, 2.f, released);
    Check(released == std::vector<int>{ 30 }, "a release keeps the listener's later events");
    Check(line.Hold(First, 2.f, 33) == 3.f, "room is made by a release");

    Check(line.Drop(3.f) == 1 && line.GetCount() == 3, "events due before a time are dropped");
    released.clear();
    line.Release(First, 10.f, released);
    line.Release(Second, 10.f, released);
    Check(released == std::vector<int>{ 31, 33, 41 }, "dropping keeps the rest in order");

    Check(line.Hold(First, 1.f, 50).has_value(), "a released line holds again");
    line.Clear();
    Check(line.IsEmpty() && !line.GetLastDue(First), "a cleared line holds nothing");

    if (failures == 0)
    {
        std::puts("delay line: all checks passed");
    }
    return failures;
}
