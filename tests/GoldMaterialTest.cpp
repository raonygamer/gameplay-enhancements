#include <gameplay/material/Blocks.hpp>
#include <gameplay/material/GoldMaterial.hpp>
#include <runner/tests/Suite.hpp>

#include <foundry/host/nv2a/TextureFormat.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace
{
    using namespace gameplay::material;

    /// @param maps Completed material bake.
    /// @return Whether every mip occupies the exact number of bytes the renderer consumes.
    bool Complete(const GoldMaterial::Maps& maps)
    {
        std::size_t required = 0;
        for (unsigned level = 0; level < maps.Levels; ++level)
            required += (maps.Width >> level) * (maps.Height >> level) * (maps.Compressed ? 1u : 4u);
        return required && maps.Images[0].size() == required && maps.Images[1].size() == required;
    }

    /// @return Whether the BC3 stream preserves colour order and independent reflectivity.
    bool CheckBlocks()
    {
        using namespace foundry::host::nv2a;
        std::array<Pixel, 32> source;
        std::array<std::byte, 32> output;
        for (unsigned i = 0; i < source.size(); ++i)
            source[i] = { 16, 132, 255, static_cast<std::uint8_t>((i & 7) * 36) };
        if (Blocks::Encode({}, {}) || Blocks::Encode(std::span(source).first(16), output) || !Blocks::Encode(source, output))
            return false;
        std::vector<std::uint32_t> pixels;
        DecodeLevel({ TextureLayout::Compressed, TexelEncoding::DXT5, 16 }, output, 8, 4, 1, 0, {}, pixels);
        if (pixels.size() != source.size())
            return false;
        for (unsigned i = 0; i < pixels.size(); ++i)
        {
            const auto p = pixels[i];
            if ((p & 255) != 16 || (p >> 16 & 255) != 255 || std::abs(static_cast<int>(p >> 24) - source[i].A) > 8)
                return false;
        }
        return true;
    }
}

/// @param argc Number of arguments including the executable.
/// @param argv The packaged gold.mask path follows the executable.
/// @return Zero for all 17 pairs of valid atlas boundaries, mip chains and both held quality tiers.
static int Run(int argc, char** argv)
{
    if (argc != 2 || !CheckBlocks())
        return 1;
    GoldMaterial material;
    std::istringstream truncated("AU01");
    std::ifstream input(argv[1], std::ios::binary);
    if (material.Read(truncated) || !material.Read(input))
        return 2;
    if (material.Bake(0, false, {}, GoldMaterial::Detail::Preview).Levels || material.Bake(GoldMaterial::Weapons.size(), true, {}, GoldMaterial::Detail::Preview).Levels)
        return 3;
    if (GoldMaterial::Resolve(0, false) || GoldMaterial::Resolve(0xDEADBEEF, true))
        return 9;
    for (std::size_t i = 0; i < GoldMaterial::Weapons.size(); ++i)
    {
        const auto& weapon = GoldMaterial::Weapons[i];
        if (GoldMaterial::Index(*black::ResourceKey::Encode(weapon.Name)) != i)
            return 4;
        for (bool world : { false, true })
        {
            const auto& atlas = world ? weapon.World : weapon.Held;
            const auto rigid = GoldMaterial::Resolve(atlas.Target, true);
            const auto hand = GoldMaterial::Resolve(atlas.Target, false);
            const auto silver = GoldMaterial::Resolve(atlas.Source, true);
            if (!rigid || rigid->Index != i || rigid->Stage != world || !silver || silver->Stage != world ||
                hand.has_value() == world || (hand && hand->Index != i))
                return 10;
            for (std::size_t j = 0; j < i; ++j)
            {
                const auto& other = GoldMaterial::Weapons[j];
                if (atlas.Target == (world ? other.World : other.Held).Target)
                    return 5;
            }
            std::vector<std::uint32_t> flat(atlas.Width * atlas.Height, 0x80646464u);
            const auto maps = material.Bake(i, world, flat, GoldMaterial::Detail::Preview);
            const auto scale = world ? 4u : 2u;
            if (!Complete(maps) || maps.Width != atlas.Width * scale || maps.Height != atlas.Height * scale)
                return 6;
            unsigned plated = 0, dark = 0;
            for (unsigned p = 0; p < maps.Width * maps.Height; ++p)
            {
                const auto alpha = std::to_integer<unsigned>(maps.Images[0][4 * p + 3]);
                if (alpha > 190)
                    ++plated;
                if (alpha < 80)
                    ++dark;
            }
            if (!plated || !dark)
                return 7;
        }
    }
    std::vector<std::uint32_t> flat(256 * 256, 0x80646464u);
    for (auto tier : { GoldMaterial::Detail::Compressed, GoldMaterial::Detail::Uncompressed })
    {
        const auto maps = material.Bake(0, false, flat, tier);
        const auto compressed = tier == GoldMaterial::Detail::Compressed;
        if (maps.Compressed != compressed || maps.Width != (compressed ? 4096u : 2048u) || !Complete(maps))
            return 8;
    }
    return 0;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run, BRUNNER_TEST_ARGUMENT);
