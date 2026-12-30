#include <gameplay/material/GoldMaterial.hpp>

#include <foundry/host/nv2a/TextureCache.hpp>
#include <runner/Disc.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <istream>

namespace gameplay::material
{
    namespace
    {
        /// The MG5 low-detail DXT1 uses a stipple. Recover the colour of transparent
        /// texels from the local opaque ones before forming any material gradients.
        /// @param pixels Original DXT1 BGRA texels.
        /// @param width Width of the source atlas.
        /// @param height Height of the source atlas.
        void FillStipple(std::vector<std::uint32_t>& pixels, unsigned width, unsigned height)
        {
            const auto source = pixels;
            for (unsigned y = 0; y < height; ++y)
            {
                for (unsigned x = 0; x < width; ++x)
                {
                    // Filter the opaque samples as well. Alternating DXT1 endpoints
                    // otherwise leave a second, lower contrast 4-by-4 dot pattern.
                    unsigned r = 0, g = 0, b = 0, count = 0;
                    for (unsigned row = y - std::min(y, 2u); row <= std::min(height - 1, y + 2); ++row)
                    {
                        for (unsigned col = x - std::min(x, 2u); col <= std::min(width - 1, x + 2); ++col)
                        {
                            const auto p = source[row * width + col];
                            if (!(p >> 24))
                                continue;
                            r += (p >> 16) & 255;
                            g += (p >> 8) & 255;
                            b += p & 255;
                            ++count;
                        }
                    }
                    if (count)
                        pixels[y * width + x] = 0xFF000000u | (r / count << 16) | (g / count << 8) | (b / count);
                }
            }
        }
    }

    std::optional<GoldMaterial::Route> GoldMaterial::Resolve(std::uint64_t fingerprint, bool rigid) noexcept
    {
        // The bonus rifle and the silver M16 alias the same source image.
        // Insert the standard targets first so those identities win every tie.
        struct Entry
        {
            std::uint64_t Key; ///< Texture cache fingerprint, zero for an empty slot.
            Route Layout;      ///< Which UV panel set describes the draw.
        };

        static constexpr std::size_t Capacity = 128;
        static_assert(Capacity > Weapons.size() * 4);
        static constexpr auto Lookup = []
        {
            std::array<Entry, Capacity> result = {};
            for (bool donor : { false, true })
            {
                for (std::size_t i = 0; i < Weapons.size(); ++i)
                {
                    for (bool stage : { false, true })
                    {
                        const auto& atlas = stage ? Weapons[i].World : Weapons[i].Held;
                        const auto key = donor ? atlas.Source : atlas.Target;
                        auto slot = key % Capacity;
                        while (result[slot].Key && result[slot].Key != key)
                            slot = (slot + 1) % Capacity;
                        if (!result[slot].Key)
                            result[slot] = { key, { i, stage } };
                    }
                }
            }
            return result;
        }();
        auto slot = fingerprint % Capacity;
        while (Lookup[slot].Key)
        {
            const auto& entry = Lookup[slot];
            if (entry.Key == fingerprint && (rigid || !entry.Layout.Stage))
                return entry.Layout;
            slot = (slot + 1) % Capacity;
        }
        return std::nullopt;
    }

    bool GoldMaterial::Read(std::istream& input)
    {
        const auto read = [&](auto& value)
        {
            return static_cast<bool>(input.read(reinterpret_cast<char*>(&value), sizeof(value)));
        };
        std::uint32_t magic;
        if (!read(magic) || magic != 0x31305541)
            return false;
        signature.resize(512 * 192);
        if (!input.read(reinterpret_cast<char*>(signature.data()), signature.size()))
            return false;

        for (std::size_t i = 0; i < Weapons.size(); ++i)
        {
            const auto& weapon = Weapons[i];
            for (unsigned world = 0; world < 2; ++world)
            {
                auto& pattern = patterns[i][world];
                const auto& atlas = world ? weapon.World : weapon.Held;
                std::array<char, 4> name;
                std::uint16_t width, height;
                std::uint32_t count;
                if (!read(name) || std::string_view(name.data(), 3) != weapon.Name.substr(4) || !read(width) || !read(height) ||
                    width != atlas.Width || height != atlas.Height || !read(pattern.Stamp) || !read(count))
                    return false;
                const auto [left, top, right, bottom] = pattern.Stamp;
                if (!world && (left >= right || top >= bottom || right > width || bottom > height))
                    return false;

                const auto size = width * height * 16u;
                if (count > size)
                    return false;
                pattern.Regions.assign(size / 4, 0);
                unsigned position = 0;
                for (unsigned j = 0; j < count; ++j)
                {
                    std::uint32_t run;
                    if (!read(run))
                        return false;
                    const auto length = run & 0x0FFFFFFF;
                    const auto code = run >> 28;
                    if (!length || length > size - position || code > 3)
                        return false;
                    // Two bits per sample. The four horizontal subsamples fit in
                    // one byte, keeping all 34 patterns below six MiB.
                    const auto end = position + length;
                    while ((position & 3) && position < end)
                    {
                        pattern.Regions[position / 4] |= static_cast<std::uint8_t>(code << (2 * (position & 3)));
                        ++position;
                    }
                    if (position + 4 <= end)
                    {
                        std::fill(pattern.Regions.begin() + position / 4, pattern.Regions.begin() + end / 4, static_cast<std::uint8_t>(code * 0x55));
                        position = end & ~3u;
                    }
                    for (; position < end; ++position)
                        pattern.Regions[position / 4] |= static_cast<std::uint8_t>(code << (2 * (position & 3)));
                }
                if (position != size)
                    return false;
            }
        }
        return true;
    }

    std::vector<std::uint32_t> GoldMaterial::Decode(const runner::Disc& disc, std::size_t index, bool world)
    {
        using namespace foundry::host::nv2a;
        if (index >= Weapons.size())
            return {};
        const auto& weapon = Weapons[index];
        const auto& atlas = world ? weapon.World : weapon.Held;
        const auto path = world ? std::format("levels/level_{:02}/stg_0001/guns{}.bin", atlas.Level, weapon.Name.substr(4) == weapon.Silver ? "" : "_s")
                                : std::format("levels/level_{:02}/fpguns/bg1_{}.db", atlas.Level, weapon.Silver);
        const auto data = disc.ReadFile(path);
        const auto format = GetTextureFormatInfo(atlas.Format);
        if (!format || data.size() < atlas.Offset)
            return {};
        const auto size = LevelBytes(*format, atlas.Width, atlas.Height, 1);
        if (size > data.size() - atlas.Offset)
            return {};
        const auto source = std::span(data).subspan(atlas.Offset, size);
        if (TextureCache::Fingerprint(source, {}) != atlas.Source)
            return {};
        std::vector<std::uint32_t> pixels;
        DecodeLevel(*format, source, atlas.Width, atlas.Height, 1, 0, {}, pixels);
        if (pixels.size() != atlas.Width * atlas.Height)
            return {};
        if (format->Encoding == TexelEncoding::DXT1)
            FillStipple(pixels, atlas.Width, atlas.Height);
        // SH5 packs the bright receiver next to the dark one. SHG vertices
        // still sample the left panel, while the barrel below belongs to both.
        if (!world && weapon.Name == "BG1_SHG")
        {
            for (unsigned y = 0; y < 226; ++y)
                std::copy_n(pixels.begin() + y * atlas.Width + 128, 62, pixels.begin() + y * atlas.Width);
        }
        return pixels;
    }
}
