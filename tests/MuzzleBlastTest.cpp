#include <gameplay/MuzzleBlast.hpp>
#include <runner/tests/Suite.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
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

    /// The opening half millisecond should have at least twice the mean power
    /// of the following recovery, measured from 1 to 3 ms.
    ///
    /// @param wave Full report at the mixer rate.
    /// @return Whether the pressure front stands above the following noise.
    bool HasFront(const Wave& wave)
    {
        constexpr auto Millisecond = gameplay::MuzzleBlast::Rate / 1000;
        const auto samples = std::span(wave);
        return 2 * Energy(samples.first(Millisecond / 2)) > Energy(samples.subspan(Millisecond, 2 * Millisecond));
    }

    /// @param wave Main discharge, after the sharp front.
    /// @return Energy between two one-pole low passes at roughly 900 Hz and 4.4 kHz.
    double PresenceEnergy(std::span<const std::int16_t> wave)
    {
        double low = 0;
        double high = 0;
        double energy = 0;
        for (const double sample : wave)
        {
            low += 0.11 * (sample - low);
            high += 0.44 * (sample - high);
            energy += (high - low) * (high - low);
        }
        return energy;
    }

    /// Compare the sharp attack to the low end independently of overall gain.
    ///
    /// @param projectile Weapon and round to audition.
    /// @return First-difference energy divided by low-band energy, or zero for a missing bass layer.
    double Brightness(const gameplay::ProjectileTable::Projectile& projectile)
    {
        std::array<std::int16_t, gameplay::MuzzleBlast::Minimum> wave{};
        double total = 0;
        double bass = 0;
        double edge = 0;
        for (std::uint32_t seed = 0; seed < 12; ++seed)
        {
            if (!gameplay::MuzzleBlast::Render(wave, projectile, seed))
            {
                return 0;
            }
            total += Energy(wave);
            double low = 0;
            double last = 0;
            for (const double value : wave)
            {
                // A one-pole low pass at about 155 Hz at the game's mixer rate.
                low += 0.02 * (value - low);
                bass += low * low;
                edge += (value - last) * (value - last);
                last = value;
            }
        }
        return bass > 0.18 * total ? edge / bass : 0;
    }
}

/// @param count Argument count.
/// @param arguments Path to the shipped assets after the program name.
/// @return Nonzero if any profile fails to produce a repeatable, decaying report.
static int Run(int count, char** arguments)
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
    if (report("SG1_AS5LF").Profile || report("SG1_RPG").Profile || report("SG2_ASR").Profile || report("BG1_AS5LF").Profile || report("BG1_RPG").Profile)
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
        for (const auto* key : { name, silver })
        {
            auto suppressed = std::string(key);
            suppressed.front() = 'S';
            const auto open = report(key);
            const auto quiet = report(suppressed);
            if (open.Profile != p || open.Suppressed || quiet.Profile != p || !quiet.Suppressed)
            {
                std::fprintf(stderr, "%s: wrong weapon or suppressor state for %s\n", name, key);
                return 1;
            }
        }
        if (!p || !MuzzleBlast::Render(first, *p, 0) || !MuzzleBlast::Render(again, *p, 0) || !MuzzleBlast::Render(other, *p, 1) || first != again || first == other)
        {
            std::fprintf(stderr, "%s: invalid seed variation\n", name);
            return 1;
        }
        // A loud initial click or a louder bass layer can mask a muffled report.
        // Check both the level (about -18 dBFS) and balance from 15 to 85 ms.
        constexpr auto Millisecond = MuzzleBlast::Rate / 1000;
        const auto a = std::span(first).subspan(15 * Millisecond, 70 * Millisecond);
        const auto b = std::span(other).subspan(15 * Millisecond, 70 * Millisecond);
        const double presence = PresenceEnergy(a) + PresenceEnergy(b);
        if (presence < 0.016 * 32768 * 32768 * (a.size() + b.size()) || presence < 0.14 * (Energy(a) + Energy(b)))
        {
            std::fprintf(stderr, "%s: weak midrange after the attack\n", name);
            return 1;
        }
        if (p->Weapon == "BG1_MGN")
        {
            const auto wave = std::span(first);
            const double snap = Energy(wave.first(2 * Millisecond));
            const double dip = Energy(wave.subspan(9 * Millisecond / 2, 2 * Millisecond));
            const double body = Energy(wave.subspan(9 * Millisecond, 2 * Millisecond));
            if (std::min(snap, body) <= 8 * dip)
            {
                std::fprintf(stderr, "missing revolver snap or main discharge\n");
                return 1;
            }
        }
        if (p->Weapon == "BG1_MGN" || p->Weapon == "BG1_SNR" || p->Round == "00_buck")
        {
            // The old fixed cutoff left only reflections after 200 ms.
            const auto wave = std::span(first);
            const double front = Energy(wave.first(100 * Millisecond));
            const double boom = Energy(wave.subspan(200 * Millisecond, 100 * Millisecond));
            if (boom < 0.10 * front || boom > 0.45 * front)
            {
                std::fprintf(stderr, "%s: missing boom or excessive sustain\n", name);
                return 1;
            }
        }
        if (p->Weapon != "BG1_MGN" && (!HasFront(first) || !HasFront(other)))
        {
            std::fprintf(stderr, "%s: pressure front buried in the report\n", name);
            return 1;
        }
        // Keep a body behind the suppressed attack, even on the shortest
        // SMGs. The shorter envelope should leave the full report 4 to 10 dB
        // below the open one without clipping the louder body.
        if (!MuzzleBlast::Render(again, *p, 0, true) || !MuzzleBlast::Render(other, *p, 1, true) || again == other ||
            !HasFront(again) || !HasFront(other) ||
            Energy(std::span(again).subspan(60 * Millisecond, 70 * Millisecond)) < 0.06 * Energy(again) ||
            Energy(again) >= 0.40 * Energy(first) || Energy(again) < 0.10 * Energy(first) ||
            std::ranges::max(again) > 31000 || std::ranges::min(again) < -31000 ||
            Energy(std::span(again).subspan(25 * Millisecond, 50 * Millisecond)) < 1e8 ||
            Energy(std::span(again).subspan(250 * Millisecond)) != 0)
        {
            std::fprintf(stderr, "%s: invalid suppressed shot\n", name);
            return 1;
        }
        // Short preview buffers must keep the first 60 ms of the full shot.
        for (const auto length : { MuzzleBlast::Minimum, MuzzleBlast::Rate * 3 / 20, MuzzleBlast::Rate / 5, MuzzleBlast::Rate / 4 })
        {
            auto shortened = std::span(other).first(length);
            other[length] = 123;
            if (!MuzzleBlast::Render(shortened, *p, 0, true) || shortened.back() != 0 || other[length] != 123 ||
                !std::ranges::equal(shortened.first(60 * Millisecond), std::span(again).first(60 * Millisecond)))
            {
                std::fprintf(stderr, "%s: truncated suppressed shot\n", name);
                return 1;
            }
            if (!MuzzleBlast::Render(shortened, *p, 0) || shortened.back() != 0 || other[length] != 123 ||
                !std::ranges::equal(shortened.first(2880), std::span(first).first(2880)))
            {
                std::fprintf(stderr, "%s: truncated report changed attack or crossed buffer boundary\n", name);
                return 1;
            }
        }
        // The previous 150 ms buffer cut off the entire late field. Keep a
        // measurable return beyond 400 ms even for the short pistol voices.
        const auto early = Energy(std::span(first).subspan(4800, 2400));
        const auto late = Energy(std::span(first).subspan(19200, 2400));
        if (late < early * 0.00005 || late > early * 0.15)
        {
            std::fprintf(stderr, "%s: missing or excessive tail\n", name);
            return 1;
        }
        const auto start = Energy(std::span(first).first(960));
        const auto end = Energy(std::span(first).last(960));
        if (first.back() != 0 || start < 1e8 || end >= start * 0.02 || std::ranges::max(first) >= 32767 || std::ranges::min(first) <= -32767)
        {
            std::fprintf(stderr, "%s: invalid attack, decay or headroom\n", name);
            return 1;
        }
    }
    // The suppressed MP5 and M16 have a brief midrange attack and a second
    // contact above the decaying muzzle noise, at different points in their cycles.
    for (const auto* key : { "SG1_MP1", "SG1_M16" })
    {
        const auto quiet = report(key);
        if (!quiet.Suppressed || !quiet.Profile)
        {
            return 1;
        }
        constexpr auto Millisecond = MuzzleBlast::Rate / 1000;
        const auto contact = quiet.Profile->Weapon == "BG1_MP1" ? 55 : 70;
        double openAttack = 0;
        double attack = 0;
        double before = 0;
        double closing = 0;
        constexpr std::uint32_t Shots = 12;
        for (std::uint32_t seed = 0; seed < Shots; ++seed)
        {
            if (!MuzzleBlast::Render(first, *quiet.Profile, seed, true) || !MuzzleBlast::Render(other, *quiet.Profile, seed))
            {
                return 1;
            }
            const auto wave = std::span(first);
            openAttack += PresenceEnergy(std::span(other).subspan(5 * Millisecond, 20 * Millisecond));
            attack += PresenceEnergy(wave.subspan(5 * Millisecond, 20 * Millisecond));
            before += PresenceEnergy(wave.subspan((contact - 12) * Millisecond, 10 * Millisecond));
            closing += PresenceEnergy(wave.subspan(contact * Millisecond, 10 * Millisecond));
        }
        // Preserve more of the midrange attack than of the whole shot. A
        // second volume cut on the mixed signal would also attenuate this band.
        if (attack < 0.40 * openAttack || attack > 0.75 * openAttack || closing < 1.2 * before)
        {
            std::fprintf(stderr, "%s: suppressed attack or cycling action lost in the report\n", key);
            return 1;
        }
    }
    // Same-round pairs used to have almost identical spectra. Each brighter gun
    // should keep its sharper attack across seeds without losing the low end.
    constexpr const char* Pairs[][2] = {
        { "BG1_GK1", "BG1_PST" },
        { "BG1_SMG", "BG1_MP1" },
        { "BG1_ASR", "BG1_M16" },
        { "BG1_SHG", "BG1_RM1" },
    };
    for (const auto& [bright, dark] : Pairs)
    {
        const double sharp = Brightness(*report(bright).Profile);
        const double deep = Brightness(*report(dark).Profile);
        if (deep <= 0 || sharp < 1.25 * deep)
        {
            std::fprintf(stderr, "%s and %s lost bass or separation (%.3f, %.3f)\n", bright, dark, sharp, deep);
            return 1;
        }
    }
    // Compare the first 100 ms across bursts. The individual attacks vary,
    // but changing between SMGs or between rifles should cost less than 1.2 dB.
    constexpr const char* Groups[][4] = {
        { "BG1_SMG", "BG1_SM3", "BG1_MP1", "BG1_P90" },
        { "BG1_AK1", "BG1_M16", "BG1_ASR", "BG1_BNS" },
    };
    for (const auto& group : Groups)
    {
        double loudest = 0;
        double quietest = 0;
        for (const auto* name : group)
        {
            const auto* profile = report(name).Profile;
            double total = 0;
            for (std::uint32_t seed = 0; seed < 12; ++seed)
            {
                if (!profile || !MuzzleBlast::Render(first, *profile, seed))
                {
                    return 1;
                }
                total += Energy(std::span(first).first(MuzzleBlast::Minimum));
            }
            quietest = loudest > 0 ? std::min(quietest, total) : total;
            loudest = std::max(loudest, total);
        }
        if (loudest > quietest * 1.32)
        {
            std::fprintf(stderr, "%s group: uneven average shot levels\n", group[0]);
            return 1;
        }
    }
    // A 10 m stock near distance should reach 40 and 100 m without boosting
    // the source. Check the 3 dB per doubling slope well beyond that radius.
    const auto gain = [](float distance)
    {
        return MuzzleBlast::WorldGain(distance, 10.f, 40.f, 1.f, 1.f);
    };
    if (gain(0.f) != 1.f || gain(5.f) >= gain(0.f) || gain(10.f) >= gain(5.f) ||
        gain(40.f) < 0.66f || gain(40.f) >= gain(10.f) || gain(100.f) < 0.44f || gain(100.f) >= gain(40.f) ||
        MuzzleBlast::WorldGain(40.f, 1.f, 40.f, 1.f, 1.f) != gain(40.f) || MuzzleBlast::WorldGain(40.f, 20.f, 40.f, 1.f, 1.f) <= gain(40.f) ||
        std::abs(gain(480.f) / gain(240.f) - std::sqrt(0.5f)) > 0.002f ||
        MuzzleBlast::WorldGain(40.f, 10.f, 40.f, 7.f, 7.f) != gain(40.f) ||
        MuzzleBlast::WorldGain(40.f, 10.f, 40.f, 1.f, 0.f) != 0.f || MuzzleBlast::WorldGain(40.f, 10.f, 40.f, 0.f, 0.f) != 0.f ||
        std::abs(MuzzleBlast::WorldGain(40.f, 10.f, 40.f, 0.8f, 0.2f) - 0.5f * gain(40.f)) > 1e-6f ||
        MuzzleBlast::WorldGain(40.f, 10.f, 40.f, 0.8f, 0.8f) != gain(40.f) ||
        gain(875.f) >= gain(750.f) * 0.5f || gain(999.f) <= 0.f || gain(1000.f) != 0.f ||
        MuzzleBlast::WorldGain(1100.f, 10.f, 1200.f, 1.f, 1.f) <= 0.f)
    {
        std::fprintf(stderr, "incorrect recording gain, pressure falloff or world range fade\n");
        return 1;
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

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run, BRUNNER_TEST_ARGUMENT);
