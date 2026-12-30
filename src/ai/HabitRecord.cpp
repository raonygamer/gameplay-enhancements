#include <gameplay/ai/HabitRecord.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay::ai
{
    void HabitRecord::Report(Habit habit, float begin, float end) noexcept
    {
        const auto index = static_cast<unsigned>(habit);
        if (!index || index >= reports.size() || !std::isfinite(begin) || !std::isfinite(end) || begin < 0.f || end < begin)
            return;
        auto& report = reports[index];
        // Neighbouring controllers do not all get their sight ray in the same frame.
        if (report.Until < 0.f || begin > report.Until + .35f)
            report.Confidence = std::min(1.f, report.Confidence + Share);
        report.Until = std::max(report.Until, end);
    }

    float HabitRecord::GetConfidence(Habit habit) const noexcept
    {
        const auto index = static_cast<unsigned>(habit);
        return index < reports.size() ? reports[index].Confidence : 0.f;
    }

    void HabitRecord::Handover() noexcept
    {
        for (auto& report : reports)
            report.Until = -1.f;
    }
}
