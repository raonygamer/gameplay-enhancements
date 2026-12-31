#include <gameplay/material/Blocks.hpp>
#include <gameplay/material/WeaponSurface.hpp>

#include <runner/tests/Suite.hpp>

#include <algorithm>
#include <bit>
#include <cstring>

namespace
{
    using gameplay::material::Pixel;
    using gameplay::material::WeaponSurface;

    /// @param bytes Uploaded BGRA sequence.
    /// @param i Offset of one texel.
    /// @return Channels in rasterizer order, without aliasing.
    Pixel Sample(std::span<const std::byte> bytes, unsigned i)
    {
        Pixel out;
        std::memcpy(&out, bytes.data() + i * sizeof(Pixel), sizeof(out));
        return out;
    }

    /// The whole chain of a flat plate stays flat, including small non-square levels.
    void Flat()
    {
        const std::vector<std::uint32_t> plate(128, 0x53413122);
        for (const bool compressed : { false, true })
        {
            const auto maps = WeaponSurface::Refine(plate, 16, 8, compressed);
            RUNNER_CHECK(maps.Width == 64 && maps.Height == 32 && maps.Levels == 4);
            constexpr unsigned Count = 64 * 32 + 32 * 16 + 16 * 8 + 8 * 4;
            RUNNER_CHECK(maps.Colour.size() == Count * 4);
            RUNNER_CHECK(maps.Detail.size() == Count * (compressed ? 1 : 4));
            for (unsigned i = 0; i < Count; ++i)
            {
                RUNNER_CHECK(std::bit_cast<std::uint32_t>(Sample(maps.Colour, i)) == plate[0]);
                if (!compressed)
                {
                    const auto m = Sample(maps.Detail, i);
                    RUNNER_CHECK(m.A == 128 && m.G == 128 && m.R == 255);
                }
            }
        }
        RUNNER_CHECK(WeaponSurface::Refine(plate, 16, 16, false).Colour.empty());
        RUNNER_CHECK(WeaponSurface::Refine(plate, 0, 16, false).Colour.empty());
    }

    /// Independent diffuse, reflectivity, normal, roughness and occlusion channels.
    void Engraving()
    {
        std::vector<std::uint32_t> plate(32 * 16, 0x60555555);
        for (unsigned row = 0; row < 16; ++row)
        {
            plate[row * 32 + 8] = 0x60292929;
            for (unsigned x = 16; x < 32; ++x)
                plate[row * 32 + x] = 0xB0C8C8C8;
        }
        const auto maps = WeaponSurface::Refine(plate, 32, 16, false);
        const auto detail = [&](unsigned x)
        {
            return Sample(maps.Detail, 32 * maps.Width + x);
        };
        const auto colour = [&](unsigned x)
        {
            return Sample(maps.Colour, 32 * maps.Width + x);
        };
        RUNNER_CHECK(detail(34).R < 220 && detail(15).R == 255);
        RUNNER_CHECK(detail(30).A > 128 && detail(38).A < 128 && detail(34).G == 128);
        RUNNER_CHECK(detail(12).B > detail(96).B);
        RUNNER_CHECK(colour(12).A == 96 && colour(96).A == 176);
        RUNNER_CHECK(colour(34).R < colour(12).R);

        // The Glock layout keeps occlusion out of the BC3 endpoint fit.
        // Both paths must apply identical occlusion to the colour chain.
        const auto packed = WeaponSurface::Refine(plate, 32, 16, true);
        RUNNER_CHECK(packed.Colour == maps.Colour);
        RUNNER_CHECK(!packed.Detail.empty() && packed.Detail.size() % 16 == 0);
        for (std::size_t block = 0; block + 16 <= packed.Detail.size(); block += 16)
            for (unsigned offset : { 8u, 10u })
            {
                std::uint16_t endpoint;
                std::memcpy(&endpoint, packed.Detail.data() + block + offset, sizeof(endpoint));
                RUNNER_CHECK((endpoint >> 11) == (endpoint & 31));
            }

        RUNNER_CHECK(colour(60).R == 85 && colour(70).R == 200);
        for (unsigned x = 56; x < 70; ++x)
            RUNNER_CHECK(detail(x).A == 128 && detail(x).G == 128 && detail(x).R == 255);
    }

    /// The MG5 checker pattern must not turn into bumps, holes or repeated shadow dots.
    void Stipple()
    {
        std::vector<std::uint32_t> pixels(32);
        for (unsigned i = 0; i < pixels.size(); ++i)
            pixels[i] = (i + i / 8) % 2 ? 0u : 0xFF514537;
        WeaponSurface::FillStipple(pixels, 8, 4);
        RUNNER_CHECK(std::ranges::all_of(pixels, [](auto p)
        {
            return p == 0xFF514537;
        }));
        pixels[0] = 0;
        WeaponSurface::FillStipple(pixels, 8, 8);
        RUNNER_CHECK(!pixels[0]);
    }

    /// The MP5 pickup repeats six high nibbles in each four-by-four patch.
    /// Recover their mean before the reflection mask also affects roughness.
    void Dither()
    {
        std::vector<std::uint32_t> pixels(16 * 16);
        for (unsigned y = 0; y < 16; ++y)
            for (unsigned x = 0; x < 16; ++x)
                pixels[y * 16 + x] = (x % 4 == 1 || (x % 4 == 3 && !(y % 2))) ? 0x44473629u : 0x33473629u;
        WeaponSurface::ResolveDither(pixels, 16, 16);
        for (unsigned y = 2; y < 14; ++y)
            for (unsigned x = 2; x < 14; ++x)
                RUNNER_CHECK(pixels[y * 16 + x] == 0x39473629u);
        const auto maps = WeaponSurface::Refine(pixels, 16, 16, false);
        const auto roughness = Sample(maps.Detail, 32 * 64 + 32).B;
        for (unsigned y = 16; y < 48; ++y)
            for (unsigned x = 16; x < 48; ++x)
            {
                RUNNER_CHECK(Sample(maps.Colour, y * 64 + x).A == 57);
                RUNNER_CHECK(Sample(maps.Detail, y * 64 + x).B == roughness);
            }
    }

    /// Preserve a hard mask step, a separate UV island, coverage and large gloss changes.
    void MaskEdges()
    {
        std::vector<std::uint32_t> pixels(16 * 8);
        for (unsigned i = 0; i < pixels.size(); ++i)
            pixels[i] = i % 16 < 8 ? 0x22473629u : 0x33473629u;
        pixels[4 * 16 + 2] = 0x33AA3629;
        pixels[4 * 16 + 5] = 0x00473629;
        pixels[4 * 16 + 11] = 0xFF473629;
        pixels[4 * 16 + 13] = 0x55473629;
        const auto original = pixels;
        WeaponSurface::ResolveDither(pixels, 16, 8);
        RUNNER_CHECK(pixels == original);
        pixels[4 * 16 + 3] = 0x33473629;
        const auto invalid = pixels;
        WeaponSurface::ResolveDither(pixels, 8, 8);
        RUNNER_CHECK(pixels == invalid);
    }

    /// Broad painted light is removed from a connected panel without changing its specular mask.
    void Illumination()
    {
        std::vector<std::uint32_t> ramp(64 * 16);
        for (unsigned i = 0; i < ramp.size(); ++i)
            ramp[i] = 0x80000000u + (52u + i % 64) * 0x010101u;
        const auto maps = WeaponSurface::Refine(ramp, 64, 16, false);
        const auto left = Sample(maps.Colour, 24);
        const auto right = Sample(maps.Colour, 232);
        RUNNER_CHECK(left.R >= 66 && right.R <= 94 && left.A == 128 && right.A == 128);
    }
}

static const runner::tests::Suite FlatTest(BRUNNER_TEST_NAME, "Preserve uniform weapon surfaces through the mip chain", Flat);
static const runner::tests::Suite EngravingTest(BRUNNER_TEST_NAME, "Separate narrow seams from UV boundaries", Engraving);
static const runner::tests::Suite LightTest(BRUNNER_TEST_NAME, "Remove slow illumination from base colour", Illumination);
static const runner::tests::Suite StippleTest(BRUNNER_TEST_NAME, "Recover low-detail MG5 before material extraction", Stipple);
static const runner::tests::Suite DitherTest(BRUNNER_TEST_NAME, "Resolve DXT3 dither in pickup reflectivity and roughness", Dither);
static const runner::tests::Suite MaskTest(BRUNNER_TEST_NAME, "Keep DXT3 material boundaries intact", MaskEdges);
