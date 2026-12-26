#include <gameplay/LeadIn.hpp>
#include <runner/tests/Suite.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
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

    /// The samples a second the checks measure at.
    constexpr std::uint32_t Rate = 20000;

    /// @param seconds A lead-in as measured.
    /// @param samples The samples it should be, at Rate.
    /// @return Whether it is.
    bool Lasts(float seconds, int samples)
    {
        return std::abs(seconds * static_cast<float>(Rate) - static_cast<float>(samples)) < 0.01f;
    }
}

/// @return The number of failed checks.
static int Run()
{
    using gameplay::LeadIn;

    Check(LeadIn::Measure({}, Rate) == 0.f, "no samples have no lead-in");
    Check(LeadIn::Measure(std::vector<std::int16_t>(1000), Rate) == 0.f, "silence has no lead-in");
    Check(LeadIn::Measure(std::vector<std::int16_t>{ 0, 0, 1000 }, 0) == 0.f, "a recording of no rate has no lead-in");
    Check(LeadIn::Measure(std::vector<std::int16_t>{ 20000, 5000, 100 }, Rate) == 0.f, "a sound that starts at once has no lead-in");

    // Noise below a tenth of the peak is not heard, whichever its sign, and the first sample at a tenth is.
    std::vector<std::int16_t> late(4000, 0);
    for (std::size_t index = 0; index < 2400; ++index)
    {
        late[index] = index % 2 ? 900 : -900;
    }
    late[2400] = -1000;
    late[3000] = 10000;
    Check(Lasts(LeadIn::Measure(late, Rate), 2400), "a lead-in ends at a tenth of the peak");
    Check(std::abs(LeadIn::Measure(late, Rate * 2) - LeadIn::Measure(late, Rate) / 2.f) < 1e-6f, "twice the rate halves the lead-in");

    // The lowest sample has no positive 16-bit counterpart.
    std::vector<std::int16_t> lowest(100, 0);
    lowest[50] = std::numeric_limits<std::int16_t>::min();
    Check(Lasts(LeadIn::Measure(lowest, Rate), 50), "a peak at the lowest sample is found");
    return failures;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
