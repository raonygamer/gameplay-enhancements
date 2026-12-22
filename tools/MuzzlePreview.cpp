#include <gameplay/MuzzleBlast.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <span>
#include <string_view>
#include <vector>

/// @param count Argument count.
/// @param arguments Asset directory, weapon ID, destination WAV and optional --burst flag.
/// @return Zero after writing three isolated shots or the two reference bursts.
int main(int count, char** arguments)
{
    using gameplay::MuzzleBlast;
    using gameplay::ProjectileTable;
    const bool burst = count == 5 && std::string_view(arguments[4]) == "--burst";
    if (count != 4 && !burst)
    {
        std::fprintf(stderr, "Usage: GameplayMuzzlePreview assets BG1_HVY output.wav [--burst]\n");
        return 1;
    }
    const std::filesystem::path assets(arguments[1]);
    auto table = ProjectileTable::Read(assets / "projectiles.json");
    const auto key = black::ResourceKey::Encode(arguments[2]);
    if (!table || !table->LoadMuzzles(assets / "guns.json") || !key)
    {
        std::fprintf(stderr, "Cannot read the profiles or encode the weapon ID\n");
        return 1;
    }
    const auto report = MuzzleBlast::FindReport(*table, *key);
    if (!report.Profile || !report.Profile->Blast)
    {
        std::fprintf(stderr, "Missing muzzle profile for %s\n", arguments[2]);
        return 1;
    }

    static_assert(std::endian::native == std::endian::little);
    constexpr std::uint32_t Rate = MuzzleBlast::Rate;
    // Milliseconds from the start of the preview. Keep the same seeds and cadence
    // across weapons so the differences in the overlap and decay are audible.
    constexpr unsigned Singles[] = { 100, 1100, 2100 };
    constexpr unsigned Bursts[] = { 120, 220, 320, 420, 1600, 1700, 1800, 1900, 2000, 2100, 2200, 2300 };
    const auto starts = burst ? std::span<const unsigned>(Bursts) : std::span<const unsigned>(Singles);
    const auto end = starts.back() * Rate / 1000 + MuzzleBlast::Samples;
    std::vector<std::int32_t> mix((end + Rate - 1) / Rate * Rate);
    std::array<std::int16_t, MuzzleBlast::Samples> shot;
    std::uint32_t seed = 343;
    for (const auto start : starts)
    {
        if (!MuzzleBlast::Render(shot, *report.Profile, seed++, report.Suppressed))
        {
            std::fprintf(stderr, "Invalid muzzle profile for %s\n", arguments[2]);
            return 1;
        }
        const auto offset = start * Rate / 1000;
        for (std::size_t i = 0; i < shot.size(); ++i)
        {
            mix[offset + i] += shot[i];
        }
    }

    // Match the M249 reference peak once per clip. Preserve the level of isolated shots.
    double gain = 1.0;
    if (burst)
    {
        const auto [low, high] = std::ranges::minmax(mix);
        const auto peak = std::max(-low, high);
        if (peak)
        {
            gain = 29500.0 / peak;
            if (report.Suppressed)
            {
                gain = std::min(1.0, gain);
            }
        }
    }
    const auto bytes = static_cast<std::uint32_t>(mix.size() * sizeof(std::int16_t));
    std::ofstream file(arguments[3], std::ios::binary | std::ios::noreplace);
    if (!file)
    {
        std::fprintf(stderr, "Cannot create %s. Choose a new path.\n", arguments[3]);
        return 1;
    }
    const auto write = [&](auto value)
    {
        file.write(reinterpret_cast<const char*>(&value), sizeof(value));
    };
    file.write("RIFF", 4);
    write(bytes + 36u);
    file.write("WAVEfmt ", 8);
    write(16u);
    write(std::uint16_t{ 1 });
    write(std::uint16_t{ 1 });
    write(Rate);
    write(Rate * 2u);
    write(std::uint16_t{ 2 });
    write(std::uint16_t{ 16 });
    file.write("data", 4);
    write(bytes);
    for (std::span remaining(mix); !remaining.empty();)
    {
        const auto block = remaining.first(std::min(shot.size(), remaining.size()));
        std::ranges::transform(block, shot.begin(), [gain](auto sample)
        {
            return static_cast<std::int16_t>(std::lround(sample * gain));
        });
        file.write(reinterpret_cast<const char*>(shot.data()), block.size() * sizeof(shot[0]));
        remaining = remaining.subspan(block.size());
    }
    file.close();
    return file ? 0 : 1;
}
