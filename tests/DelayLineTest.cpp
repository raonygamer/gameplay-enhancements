#include <gameplay/DelayLine.hpp>
#include <runner/tests/Suite.hpp>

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
static int Run()
{
    gameplay::DelayLine<int> line(4);
    Check(line.IsEmpty() && line.GetCapacity() == 4, "a new line holds nothing");
    Check(!line.GetLastDue(First), "a new line has nothing due");

    Check(line.Hold(First, 1.f, 10), "an event is held");
    Check(line.Hold(Second, 0.5f, 20), "another listener's event is held");
    Check(line.Hold(First, 0.8f, 11), "a later event may be due sooner");
    Check(line.GetLastDue(First) == 0.8f && line.GetLastDue(Second) == 0.5f, "each listener's last held event's time");

    std::vector<int> released;
    line.Release(First, 0.7f, released);
    Check(released.empty() && line.GetCount() == 3, "nothing is released before its time");
    line.Release(First, 0.9f, released);
    Check(released == std::vector<int>{ 11 } && line.GetCount() == 2, "an event due sooner passes one held earlier");
    released.clear();
    line.Release(Second, 0.9f, released);
    Check(released == std::vector<int>{ 20 } && line.GetCount() == 1, "only the listener's due events are released");
    released.clear();
    line.Release(First, 1.f, released);
    Check(released == std::vector<int>{ 10 } && line.IsEmpty(), "the rest comes at its time");

    released.clear();
    Check(line.Hold(First, 2.f, 30) && line.Hold(First, 3.f, 31) && line.Hold(Second, 2.5f, 40) && line.Hold(Second, 4.f, 41), "the line fills");
    Check(!line.Hold(First, 5.f, 32) && line.GetCount() == 4, "a full line holds nothing more");
    line.Release(First, 2.f, released);
    Check(released == std::vector<int>{ 30 }, "a release keeps the listener's later events");
    Check(line.Hold(First, 3.f, 33), "room is made by a release");
    released.clear();
    line.Release(First, 3.f, released);
    Check(released == std::vector<int>{ 31, 33 }, "events due together come in the order held");

    Check(line.Hold(First, 2.f, 34) && line.Drop(3.f) == 2 && line.GetCount() == 1, "events due before a time are dropped");
    released.clear();
    line.Release(Second, 10.f, released);
    Check(released == std::vector<int>{ 41 }, "dropping keeps the rest");

    Check(line.Hold(First, 1.f, 50), "a released line holds again");
    line.Clear();
    Check(line.IsEmpty() && !line.GetLastDue(First), "a cleared line holds nothing");

    if (failures == 0)
    {
        std::puts("delay line: all checks passed");
    }
    return failures;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
