#include <gameplay/MuzzleBlast.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string_view>

namespace
{
    /// One dry report at the mixer rate.
    using Wave = std::array<std::int16_t, gameplay::MuzzleBlast::Samples>;

    /// @param wave Region of the report.
    /// @return Sum of squared PCM samples in that region.
    double Energy(std::span<const std::int16_t> wave)
    {
        double energy = 0;
        for (const double value : wave)
        {
            energy += value * value;
        }
        return energy;
    }
}

/// @param count Argument count.
/// @param arguments Path to the shipped assets after the program name.
/// @return Nonzero if any profile fails to produce a repeatable, decaying report.
int main(int count, char** arguments)
{
    using gameplay::MuzzleBlast;
    using gameplay::ProjectileTable;
    if (count != 2)
    {
        return 1;
    }
    const std::filesystem::path assets(arguments[1]);
    auto table = ProjectileTable::Read(assets / "projectiles.json");
    if (!table || !table->LoadMuzzles(assets / "guns.json"))
    {
        return 1;
    }
    // The silver bank changes the first-person sample key only. Check the irregular
    // names as well as the two distinct M16s and the suppressed weapon namespace.
    const auto report = [&](std::string_view name)
    {
        return MuzzleBlast::FindReport(*table, *black::ResourceKey::Encode(name));
    };
    if (report("SG1_ASR") || report("SG1_AK5") || report("BG1_AS5LF") || report("BG1_RPG"))
    {
        std::fprintf(stderr, "unrelated sample mistaken for a silver report\n");
        return 1;
    }
    constexpr const char* Banks[][2] = {
        { "BG1_PST", "BG1_PS5" },
        { "BG1_GK1", "BG1_GK5" },
        { "BG1_MGN", "BG1_MG5" },
        { "BG1_SHG", "BG1_SH5" },
        { "BG1_RM1", "BG1_RM5" },
        { "BG1_SMG", "BG1_SM5" },
        { "BG1_SM3", "BG1_MC5" },
        { "BG1_MP1", "BG1_MP5" },
        { "BG1_P90", "BG1_P95" },
        { "BG1_ASR", "BG1_AS5" },
        { "BG1_AK1", "BG1_AK5" },
        { "BG1_M16", "BG1_M45" },
        { "BG1_BNS", "BG1_BNS" },
        { "BG1_HVY", "BG1_HV5" },
        { "BG1_SNR", "BG1_SN5" },
    };
    Wave first{}, again{}, other{};
    for (const auto& [name, silver] : Banks)
    {
        const auto* p = table->Find(*black::ResourceKey::Encode(name));
        if (report(silver) != p || report(name) != p)
        {
            std::fprintf(stderr, "%s: wrong weapon for sample %s\n", name, silver);
            return 1;
        }
        if (!p || !MuzzleBlast::Render(first, *p, 0) || !MuzzleBlast::Render(again, *p, 0) || !MuzzleBlast::Render(other, *p, 1) || first != again || first == other)
        {
            std::fprintf(stderr, "%s: invalid seed variation\n", name);
            return 1;
        }
        // Level sound budgets trim the tail without changing the first 60 ms.
        for (const auto length : { MuzzleBlast::Minimum, MuzzleBlast::Rate * 3 / 20, MuzzleBlast::Rate / 5, MuzzleBlast::Rate / 4 })
        {
            auto shortened = std::span(other).first(length);
            other[length] = 123;
            if (!MuzzleBlast::Render(shortened, *p, 0) || shortened.back() != 0 || other[length] != 123 ||
                !std::ranges::equal(shortened.first(2880), std::span(first).first(2880)))
            {
                std::fprintf(stderr, "%s: truncated report changed attack or crossed buffer boundary\n", name);
                return 1;
            }
        }
        const auto start = Energy(std::span(first).first(960));
        const auto end = Energy(std::span(first).last(960));
        if (first.back() != 0 || start < 1e8 || end >= start * 0.02 || std::ranges::max(first) >= 32767 || std::ranges::min(first) <= -32767)
        {
            std::fprintf(stderr, "%s: invalid attack, decay or headroom\n", name);
            return 1;
        }
    }
    ProjectileTable::Projectile example{ "BG1_AK1", 715.f, 0.00792f, 0.0268f, "7.62x39" };
    if (MuzzleBlast::Render(first, example, 1) || Energy(first) != 0)
    {
        std::fprintf(stderr, "missing profile did not clear the wave\n");
        return 1;
    }
    example.Blast = ProjectileTable::Muzzle{ 0.5f, 1.f };
    MuzzleBlast::Render(first, example, 42);
    example.Blast->PressureScale = 0.5f;
    MuzzleBlast::Render(again, example, 42);
    example.Blast->BarrelLength = 0.2f;
    auto tooShort = std::span(other).first(MuzzleBlast::Minimum - 1);
    if (MuzzleBlast::Render(tooShort, example, 42) || Energy(tooShort) != 0)
    {
        std::fprintf(stderr, "undersized report was not silenced\n");
        return 1;
    }
    MuzzleBlast::Render(other, example, 42);
    if (Energy(first) <= Energy(again) || again == other)
    {
        std::fprintf(stderr, "the profile did not affect the sound\n");
        return 1;
    }
    return 0;
}
