#include <gameplay/material/GoldMaterial.hpp>

#include <gameplay/material/Blocks.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace gameplay::material
{
    namespace
    {
        /// @param v A material channel in byte units.
        /// @return The closest representable byte.
        std::uint8_t Byte(float v) noexcept
        {
            return static_cast<std::uint8_t>(std::clamp(v + .5f, 0.f, 255.f));
        }

        /// Native, light-independent features. Colour is the untreated material.
        struct Features
        {
            Pixel Untreated;   ///< Cleaned RGB with its own reflectivity.
            std::uint8_t X;    ///< Tangent slope towards increasing U.
            std::uint8_t Y;    ///< Tangent slope towards decreasing V.
            std::uint8_t AO;   ///< Local crevice attenuation.
            std::uint8_t Wear; ///< Signed small-scale relief around 128.
        };

        /// @param a Left or upper sample.
        /// @param b Right or lower sample.
        /// @param t Weight of the second sample, in units of 1/256.
        /// @return Independent interpolants for all eight channels.
        Features Mix(Features a, Features b, unsigned t) noexcept
        {
            constexpr std::uint64_t Low = 0x00FF00FF00FF00FFULL;
            constexpr std::uint64_t Half = 0x0080008000800080ULL;
            const auto l = std::bit_cast<std::uint64_t>(a);
            const auto r = std::bit_cast<std::uint64_t>(b);
            const auto blend = [t](std::uint64_t x, std::uint64_t y)
            {
                return ((x & Low) * (256 - t) + (y & Low) * t + Half) & ~Low;
            };
            return std::bit_cast<Features>((blend(l, r) >> 8) | blend(l >> 8, r >> 8));
        }

        /// @param pixels Decoded colour and sphere-map weight from the donor.
        /// @param mask Four samples per source axis.
        /// @param width Source width.
        /// @param height Source height.
        /// @return Native material fields with baked broad illumination removed.
        std::vector<Features> Separate(std::span<const std::uint32_t> pixels, std::span<const std::uint8_t> mask, unsigned width, unsigned height)
        {
            std::vector<float> luma(pixels.size());
            std::vector<float> relief(pixels.size());
            std::vector<Features> features(pixels.size());
            const auto region = [&](unsigned x, unsigned y)
            {
                return (mask[(y * 4 + 2) * width + x] >> 4) & 3;
            };
            for (unsigned i = 0; i < pixels.size(); ++i)
            {
                const auto p = std::bit_cast<Pixel>(pixels[i]);
                luma[i] = (p.R + 2 * p.G + p.B) * .25f;
            }

            // Separate the local residual from the broad painted highlight. A summed
            // area table keeps the two blur radii independent of the atlas contents.
            const auto pitch = width + 1;
            std::vector<float> integral(pitch * (height + 1));
            for (unsigned y = 0; y < height; ++y)
            {
                float row = 0;
                for (unsigned x = 0; x < width; ++x)
                {
                    const auto i = y * width + x;
                    row += luma[i];
                    integral[(y + 1) * pitch + x + 1] = integral[y * pitch + x + 1] + row;
                }
            }
            const auto mean = [&](unsigned x, unsigned y, unsigned radius)
            {
                const auto left = x - std::min(radius, x), top = y - std::min(radius, y);
                const auto right = std::min(width, x + radius + 1), bottom = std::min(height, y + radius + 1);
                return (integral[bottom * pitch + right] - integral[bottom * pitch + left] -
                        integral[top * pitch + right] + integral[top * pitch + left]) /
                       ((right - left) * (bottom - top));
            };
            for (unsigned y = 0; y < height; ++y)
            {
                for (unsigned x = 0; x < width; ++x)
                {
                    const auto i = y * width + x;
                    const auto p = std::bit_cast<Pixel>(pixels[i]);
                    const float local = mean(x, y, 2), broad = mean(x, y, 9);
                    const float fine = (luma[i] - local) / (local + 32.f);
                    const float body = (local - broad) / (broad + 40.f);
                    // Polished panels lose the old lettering in relief as well as in colour.
                    const auto material = region(x, y);
                    const float surface = material == 3 ? 0.f : std::clamp(fine + .21f * body, -.85f, .85f);
                    relief[i] = surface;
                    const auto tone = std::clamp(22.f + .32f * broad + .13f * local + 36.f * surface, 14.f, 115.f);
                    const float paint = std::clamp((std::max({ p.R, p.G, p.B }) - std::min({ p.R, p.G, p.B }) - 8.f) * .065f, .6f, 1.f);
                    auto& f = features[i];
                    f.Untreated = {
                        Byte(tone + (p.B - luma[i]) * paint), Byte(tone + (p.G - luma[i]) * paint), Byte(tone + (p.R - luma[i]) * paint),
                        Byte(12 + p.A * .23f + std::max(0.f, surface) * 32)
                    };
                    const float recess = std::max(0.f, -surface - .07f) + .12f * std::max(0.f, -body - .17f);
                    f.AO = Byte(255 * std::max(.38f, 1 - recess * .94f));
                    f.Wear = Byte(128.f + 144.f * surface);
                }
            }

            // A masked centre difference prevents an unrelated neighbouring UV island
            // from producing a raised seam. Map Y points up, unlike texture V.
            for (unsigned y = 0; y < height; ++y)
            {
                for (unsigned x = 0; x < width; ++x)
                {
                    const auto i = y * width + x;
                    const auto code = region(x, y);
                    const auto neighbour = [&](unsigned u, unsigned v)
                    {
                        return u < width && v < height && region(u, v) == code ? relief[v * width + u] : relief[i];
                    };
                    features[i].X = Byte(128 + 76 * (neighbour(x - 1, y) - neighbour(x + 1, y)));
                    features[i].Y = Byte(128 + 76 * (neighbour(x, y + 1) - neighbour(x, y - 1)));
                }
            }
            return features;
        }

        /// @param seed Unique coordinate and source seed.
        /// @return Deterministic fine grain, independent of view and draw order.
        unsigned Grain(unsigned seed) noexcept
        {
            seed ^= seed >> 16;
            seed *= 0x7FEB352Du;
            seed ^= seed >> 15;
            seed *= 0x846CA68Bu;
            return seed ^ (seed >> 16);
        }

        /// @param f Local material features.
        /// @param code UV material index.
        /// @param noise Stable procedural grain.
        /// @param brush Faint directional brushing.
        /// @param base Colour and specular mask.
        /// @param surface Normal slopes, occlusion and roughness.
        void Shade(Features f, unsigned code, unsigned noise, int brush, Pixel& base, Pixel& surface) noexcept
        {
            const int fine = static_cast<int>(noise & 15) - 8;
            const int nx = static_cast<int>((noise >> 4) & 15) - 8;
            const int ny = static_cast<int>((noise >> 8) & 15) - 8;
            const auto wear = static_cast<int>(f.Wear) - 128;
            const bool gold = code == 1 || code == 3;
            if (gold)
            {
                // Match the Glock's .86/.446/.089 linear coat and .89 sphere
                // weight. Wear brings exposed edges towards paler underlying metal.
                const float grain = .22f * fine + .3f * brush + .105f * wear;
                const float edge = std::max(0, wear - 20) * .24f;
                base = { Byte(84 + grain + edge * 1.9f), Byte(178 + grain + edge * .74f), Byte(239 + grain - edge * .4f), Byte(227 + grain * .5f) };
                surface = { Byte(98 + .66f * fine + brush - .08f * wear), Byte(f.Y + .64f * ny + brush), f.AO, Byte(f.X + .61f * nx) };
            }
            else if (code == 2)
            {
                // Replacement steel controls and black sight paint discard the
                // donor's baked white glints and their derived relief together.
                const auto tone = Byte(30 + .33f * fine + .3f * brush);
                base = { tone, tone, tone, 18 };
                surface = { Byte(156 + .85f * fine), Byte(128 + .63f * ny), 255, Byte(128 + .63f * nx) };
            }
            else
            {
                const auto p = f.Untreated;

                const float grain = .32f * fine;
                base = { Byte(p.B + grain), Byte(p.G + grain), Byte(p.R + grain), p.A };
                surface = { Byte(166 + fine - .4f * p.A - .12f * wear), Byte(f.Y + 1.3f * ny), f.AO, Byte(f.X + 1.3f * nx) };
            }
        }

        /// Adds short hairline abrasions to exposed metal in stable texture space.
        /// @param base Colour and sphere mask of the current row.
        /// @param surface Surface channels of the same row.
        /// @param side Full level width.
        /// @param y Current row index.
        /// @param seed Weapon-specific deterministic seed.
        void Scuffs(Pixel* base, Pixel* surface, unsigned side, unsigned y, unsigned seed) noexcept
        {
            // Independent brush strokes fit inside a cell. Each stroke crosses
            // several rows and varies in slope, length, pressure and falloff.
            constexpr unsigned Width = 96, Height = 24;
            const auto row = y / Height;
            const auto v = static_cast<int>(y % Height);
            for (unsigned col = 0; col < side; col += Width)
            {
                const auto sample = Grain(seed + row * 479 + col);
                if ((sample & 3u) != 0)
                    continue;
                const int start = 9 + static_cast<int>(sample >> 2 & 7);
                const int offset = static_cast<int>(sample >> 5 & 15) - 8;
                const int distance = v - start;
                if (std::abs(distance) > 9)
                    continue;
                const auto x0 = col + ((sample >> 9) & 31);
                const int count = 12 + static_cast<int>((sample >> 14) & 47);
                const float strength = 4.f + static_cast<float>((sample >> 20) & 15);
                for (int i = 0; i < count && x0 + i < side; ++i)
                {
                    const float t = static_cast<float>(i) / count;
                    const auto delta = distance - offset * t;
                    if (std::abs(delta) >= 1.5f)
                        continue;
                    auto& c = base[x0 + i];
                    if (c.A < 192)
                        continue;
                    auto& m = surface[x0 + i];
                    const auto pressure = strength * (1.f - std::abs(delta) / 1.5f) * (4.f * t * (1.f - t));
                    c.B = Byte(c.B + 1.7f * pressure);
                    c.G = Byte(c.G + pressure);
                    c.R = Byte(c.R + .4f * pressure);
                    c.A = Byte(c.A - .8f * pressure);
                    m.B = Byte(m.B + 1.45f * pressure);
                    m.G = Byte(m.G + 3.1f * pressure * delta);
                    m.A = Byte(m.A - 3.1f * pressure * delta * offset / count);
                }
            }
        }

        /// @param texels Four rows of a single material channel group.
        /// @param image Destination for the encoded mip chain.
        /// @param compressed Whether to emit BC3 or uncompressed BGRA8.
        void Append(std::span<const Pixel> texels, std::vector<std::byte>& image, bool compressed)
        {
            if (!compressed)
            {
                const auto raw = std::as_bytes(texels);
                image.insert(image.end(), raw.begin(), raw.end());
                return;
            }
            const auto offset = image.size();
            image.resize(offset + texels.size());
            Blocks::Encode(texels, std::span(image).subspan(offset));
        }

        /// @param a Upper left texel.
        /// @param b Upper right texel.
        /// @param c Lower left texel.
        /// @param d Lower right texel.
        /// @return A filtered mip texel. The alpha channel is always independent.
        Pixel Average(Pixel a, Pixel b, Pixel c, Pixel d) noexcept
        {
            const auto mean = [](unsigned w, unsigned x, unsigned y, unsigned z)
            {
                return static_cast<std::uint8_t>((w + x + y + z + 2) / 4);
            };
            return { mean(a.B, b.B, c.B, d.B), mean(a.G, b.G, c.G, d.G), mean(a.R, b.R, c.R, d.R), mean(a.A, b.A, c.A, d.A) };
        }
    }

    GoldMaterial::Maps GoldMaterial::Bake(std::size_t index, bool world, std::span<const std::uint32_t> pixels, Detail detail) const
    {
        if (index >= Weapons.size() || signature.empty())
            return {};
        const auto& weapon = Weapons[index];
        const auto& atlas = world ? weapon.World : weapon.Held;
        const auto& pattern = patterns[index][world];
        const auto width = atlas.Width, height = atlas.Height;
        if (pixels.size() != width * height || pattern.Regions.size() != pixels.size() * 4)
            return {};
        unsigned scale = world ? 4 : 2;
        if (!world && detail != Detail::Preview && detail != Detail::PreviewBC3)
            scale = (detail == Detail::Compressed ? 4096u : 2048u) / width;
        Maps result;
        result.Width = width * scale;
        result.Height = height * scale;
        result.Levels = std::bit_width(std::min(result.Width, result.Height)) - 2;
        result.Compressed = detail == Detail::Compressed || detail == Detail::PreviewBC3;
        constexpr unsigned Channels = 2;
        const auto features = Separate(pixels, pattern.Regions, width, height);
        const auto seed = static_cast<unsigned>(atlas.Source);
        const auto side = result.Width;
        const auto stride = width;
        const auto [left, top, right, bottom] = pattern.Stamp;
        const auto startX = left * scale, endX = right * scale, startY = top * scale, endY = bottom * scale;
        const auto size = side * result.Height * (result.Compressed ? 1u : 4u);
        std::array<std::vector<Pixel>, 2> rows, smaller;
        for (unsigned j = 0; j < Channels; ++j)
        {
            result.Images[j].reserve((size * 4ull + 2) / 3);
            smaller[j].resize(side * result.Height / 4);
        }
        rows[0].resize(side * 4);
        rows[1].resize(side * 4);
        std::vector<Features> line(width);
        for (unsigned y = 0; y < result.Height; ++y)
        {
            const auto t = std::clamp(static_cast<int>((2 * y + 1) * (128 / scale)) - 128, 0, static_cast<int>((height - 1) << 8));
            const unsigned a = t >> 8, b = std::min(height - 1, a + 1);
            for (unsigned x = 0; x < width; ++x)
                line[x] = Mix(features[a * width + x], features[b * width + x], t & 255);
            const auto* mask = pattern.Regions.data() + ((y * 4 + 2) / scale) * stride;
            auto* base = rows[0].data() + (y % 4) * side;
            auto* surface = rows[1].data() + (y % 4) * side;
            for (unsigned x = 0; x < side; ++x)
            {
                const auto u = std::clamp(static_cast<int>((2 * x + 1) * (128 / scale)) - 128, 0, static_cast<int>((width - 1) << 8));
                const unsigned i = u >> 8;
                const auto f = Mix(line[i], line[std::min(width - 1, i + 1)], u & 255);
                const auto noise = Grain(seed + y * side + x);
                const auto brush = static_cast<int>(Grain(seed + y * 8191 + (x >> 5)) & 7) - 3;
                const auto texel = (x * 4 + 2) / scale;
                const auto region = (mask[texel / 4] >> (2 * (texel & 3))) & 3;
                Shade(f, region, noise, brush, base[x], surface[x]);
            }
            if (side >= 2048)
                Scuffs(base, surface, side, y, seed);
            if (!world && y >= startY && y < endY)
            {
                const auto v = (y - startY) * 192 / (endY - startY);
                for (unsigned x = startX; x < endX; ++x)
                {
                    const auto u = (x - startX) * 512 / (endX - startX);
                    const auto i = v * 512 + u;
                    const auto ink = signature[i] / 255.f;
                    const auto etched = [ink](float original, float value)
                    {
                        return Byte(original + (value - original) * ink);
                    };
                    auto& p = base[x];
                    auto& m = surface[x];
                    p = { etched(p.B, 22), etched(p.G, 40), etched(p.R, 59), etched(p.A, 28) };
                    m.B = etched(m.B, 136);
                    if (u > 1 && u < 510 && v > 1 && v < 190)
                    {
                        m.A = Byte(m.A + .25f * (signature[i + 2] - signature[i - 2]));
                        m.G = Byte(m.G + .25f * (signature[i - 1024] - signature[i + 1024]));
                    }
                }
            }
            if (y % 4 != 3)
                continue;
            for (unsigned j = 0; j < Channels; ++j)
            {
                if (j == 0)
                {
                    for (std::size_t x = 0; x < rows[0].size(); ++x)
                    {
                        const auto attenuation = std::sqrt(rows[1][x].R / 255.f);
                        auto& p = rows[0][x];
                        p.B = Byte(p.B * attenuation);
                        p.G = Byte(p.G * attenuation);
                        p.R = Byte(p.R * attenuation);
                    }
                }
                Append(rows[j], result.Images[j], result.Compressed);
                const auto& strip = rows[j];
                for (unsigned pair = 0; pair < 2; ++pair)
                {
                    const auto offset = pair * side * 2;
                    const auto target = (y / 4) * side + pair * (side / 2);
                    for (unsigned x = 0; x < side; x += 2)
                    {
                        const auto src = offset + x;
                        smaller[j][target + x / 2] = Average(strip[src], strip[src + 1], strip[src + side], strip[src + side + 1]);
                    }
                }
            }
        }
        // From level one down the smaller chain fits in one quarter-size scratch
        // allocation, overwritten in place once each source row has been consumed.
        for (unsigned j = 0; j < Channels; ++j)
        {
            auto& mip = smaller[j];
            for (unsigned level = 1; level < result.Levels; ++level)
            {
                const auto w = side >> level, h = result.Height >> level;
                for (unsigned y = 0; y < h; y += 4)
                    Append(std::span(mip).subspan(y * w, 4 * w), result.Images[j], result.Compressed);
                for (unsigned y = 0; y < h; y += 2)
                {
                    for (unsigned x = 0; x < w; x += 2)
                    {
                        const auto source = y * w + x;
                        mip[(y / 2) * (w / 2) + x / 2] = Average(mip[source], mip[source + 1], mip[source + w], mip[source + w + 1]);
                    }
                }
            }
        }
        return result;
    }
}
