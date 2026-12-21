#include <gameplay/MuzzleBlast.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <array>
#include <bit>
#include <cstdio>
#include <filesystem>
#include <fstream>

/// @param count Argument count.
/// @param arguments Asset directory, weapon ID and destination WAV after the program name.
/// @return Zero after writing three variations of one weapon's dry report.
int main(int count, char** arguments)
{
    using gameplay::MuzzleBlast;
    using gameplay::ProjectileTable;
    if (count != 4)
    {
        std::fprintf(stderr, "Usage: GameplayMuzzlePreview assets BG1_AK1 output.wav\n");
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
    const auto* projectile = MuzzleBlast::FindReport(*table, *key);
    if (!projectile || !projectile->Blast)
    {
        std::fprintf(stderr, "Missing muzzle profile for %s\n", arguments[2]);
        return 1;
    }

    static_assert(std::endian::native == std::endian::little);
    constexpr std::uint32_t Rate = MuzzleBlast::Rate;
    constexpr std::uint32_t Takes = 3;
    constexpr std::uint32_t Bytes = Takes * Rate * sizeof(std::int16_t);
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
    write(Bytes + 36u);
    file.write("WAVEfmt ", 8);
    write(16u);
    write(std::uint16_t{ 1 });
    write(std::uint16_t{ 1 });
    write(Rate);
    write(Rate * 2u);
    write(std::uint16_t{ 2 });
    write(std::uint16_t{ 16 });
    file.write("data", 4);
    write(Bytes);
    std::array<std::int16_t, Rate> second{};
    for (std::uint32_t take = 0; take < Takes; ++take)
    {
        if (!MuzzleBlast::Render(std::span(second).subspan<Rate / 10, MuzzleBlast::Samples>(), *projectile, 343 + take))
        {
            std::fprintf(stderr, "Invalid muzzle profile for %s\n", arguments[2]);
            return 1;
        }
        file.write(reinterpret_cast<const char*>(second.data()), sizeof(second));
    }
    file.close();
    return file ? 0 : 1;
}
