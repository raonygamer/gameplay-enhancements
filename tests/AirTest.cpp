#include <gameplay/Air.hpp>
#include <runner/tests/Suite.hpp>

#include <cmath>
#include <cstdio>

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

    /// @param air The air.
    /// @param frequency A tone's frequency in hertz.
    /// @param perKilometre The absorption expected in decibels a kilometre.
    /// @return Whether the air absorbs the tone within 2 % of it.
    bool Absorbs(const gameplay::Air& air, double frequency, double perKilometre)
    {
        return std::abs(air.GetAbsorption(frequency) * 1000.0 / perKilometre - 1.0) < 0.02;
    }
}

/// @return The number of failed checks.
static int Run()
{
    const gameplay::Air air;
    Check(Absorbs(air, 1000.0, 4.66), "1 kHz at 20 °C and 50 % as ISO 9613-1 lists it");
    Check(Absorbs(air, 2000.0, 9.86), "2 kHz at 20 °C and 50 % as ISO 9613-1 lists it");
    Check(Absorbs(air, 4000.0, 29.7), "4 kHz at 20 °C and 50 % as ISO 9613-1 lists it");
    Check(Absorbs(air, 8000.0, 105.0), "8 kHz at 20 °C and 50 % as ISO 9613-1 lists it");
    Check(air.GetAbsorption(500.0) < air.GetAbsorption(5000.0) && air.GetAbsorption(5000.0) < air.GetAbsorption(10000.0), "higher tones lose more");
    Check(air.GetAbsorption(0.0) == 0.0, "a constant pressure loses nothing");

    gameplay::Air dry;
    dry.RelativeHumidity = 10.f;
    Check(dry.GetAbsorption(5000.0) > air.GetAbsorption(5000.0), "dry air takes more of 5 kHz");
    return failures;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
