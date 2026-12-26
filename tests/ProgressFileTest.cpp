#include <gameplay/ProgressFile.hpp>
#include <runner/tests/Suite.hpp>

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
}

static int Run()
{
    gameplay::InsaneSlots slots;
    slots.fill(gameplay::UnplayedMissions());
    slots[1][3].Result = black::MissionResult::TargetMet;
    slots[2][7].Result = black::MissionResult::Completed;

    const auto file = gameplay::ProgressFile::Make(slots);
    Check(file.Tag == gameplay::ProgressFile::Magic && file.Format == gameplay::ProgressFile::Version, "made file carries its tag and version");
    const auto read = file.Read();
    Check(read.has_value(), "made file reads");
    Check(read && (*read)[1][3].Result == black::MissionResult::TargetMet && (*read)[2][7].Result == black::MissionResult::Completed && (*read)[0][0].Result == black::MissionResult::Unplayed, "slots read back as written");

    bool zero = true;
    for (const std::byte value : file.Unused)
    {
        zero = zero && value == std::byte{};
    }
    for (const std::byte value : file.Signature)
    {
        zero = zero && value == std::byte{};
    }
    Check(zero, "unused bytes and signature start zeroed");

    auto other = file;
    other.Tag = { 'P', 'R', 'O', 'F' };
    Check(!other.Read(), "another tag is refused");
    other = file;
    other.Format = gameplay::ProgressFile::Version + 1;
    Check(!other.Read(), "another version is refused");
    return failures == 0 ? 0 : 1;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
