#include <gameplay/material/WeaponSurface.hpp>

#include <gameplay/material/Blocks.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>

namespace gameplay::material
{
    namespace
    {
        constexpr unsigned Scale = WeaponSurface::Scale; ///< Even number of samples between adjacent source centres.
        using Colour = std::array<float, 4>;             ///< Intermediate BGRA with full interpolation precision.

        /// @param source Packed BGRA.
        /// @return Channels kept separate through both filter axes.
        Colour Expand(std::uint32_t source) noexcept
        {
            const auto pixel = std::bit_cast<Pixel>(source);
            return { float(pixel.B), float(pixel.G), float(pixel.R), float(pixel.A) };
        }

        /// @param sample BGRA sample in byte units.
        /// @return Luminance used for choosing the local edge direction.
        float Luma(const Colour& sample) noexcept
        {
            return (sample[0] + 5.f * sample[1] + 2.f * sample[2]) * .125f;
        }

        /// @param a Sample preceding the interval.
        /// @param b First sample of the interval.
        /// @param c Second sample of the interval.
        /// @param d Sample following the interval.
        /// @param t Fraction of the interval.
        /// @return Catmull-Rom estimate for the four channels.
        Colour Cubic(const Colour& a, const Colour& b, const Colour& c, const Colour& d, float t) noexcept
        {
            Colour result;
            const float s = 1.f - t;
            for (unsigned i = 0; i < result.size(); ++i)
            {
                const float first = b[i] * 2.f - a[i] - c[i];
                const float second = c[i] * 2.f - b[i] - d[i];
                result[i] = b[i] * s + c[i] * t + .5f * s * t * (s * first + t * second);
            }
            return result;
        }

        /// One source cell. Choose the flatter diagonal to follow narrow markings
        /// without smearing them. Clamp filtered colours to avoid halos near UV seams.
        struct Cell
        {
            Colour Low;   ///< Lowest value of each channel on this cell.
            Colour High;  ///< Highest value of each channel.
            Colour Cross; ///< Signed difference between the two pairs of diagonal samples.
            float Axis;   ///< Strength and orientation of the selected diagonal.

            /// @param a Upper left sample.
            /// @param b Upper right sample.
            /// @param c Lower left sample.
            /// @param d Lower right sample.
            Cell(const Colour& a, const Colour& b, const Colour& c, const Colour& d) noexcept
            {
                for (unsigned i = 0; i < Low.size(); ++i)
                {
                    Low[i] = std::min({ a[i], b[i], c[i], d[i] });
                    High[i] = std::max({ a[i], b[i], c[i], d[i] });
                    Cross[i] = a[i] + d[i] - b[i] - c[i];
                }
                const float main = std::abs(Luma(a) - Luma(d));
                const float other = std::abs(Luma(b) - Luma(c));
                Axis = .7f * (other - main) / (12.f + main + other);
            }

            /// @param sample Separable cubic estimate.
            /// @param u Horizontal position in the source cell.
            /// @param v Vertical position in the source cell.
            /// @return Edge-matched sample bounded per channel, including alpha.
            Pixel Filter(Colour sample, float u, float v) const noexcept
            {
                const float weight = Axis * (Axis > 0.f ? std::min(u * (1.f - v), v * (1.f - u)) : std::min(u * v, (1.f - u) * (1.f - v)));
                std::array<std::uint8_t, 4> result;
                for (unsigned i = 0; i < sample.size(); ++i)
                {
                    const float value = sample[i] + Cross[i] * weight;
                    const float sharp = value + .14f * (value - .5f * (Low[i] + High[i]));
                    result[i] = static_cast<std::uint8_t>(std::clamp(sharp, Low[i], High[i]) + .5f);
                }
                return std::bit_cast<Pixel>(result);
            }
        };

        /// @param pixels Decoded colour and reflection mask.
        /// @param width Original atlas width.
        /// @param height Original atlas height.
        /// @return Reconstructed texture with the same normalized texel centres.
        std::vector<Pixel> Enlarge(std::span<const std::uint32_t> pixels, unsigned width, unsigned height)
        {
            const unsigned stride = width * Scale;
            std::vector<Pixel> result(stride * height * Scale);
            for (unsigned y = 0; y <= height; ++y)
                for (unsigned x = 0; x <= width; ++x)
                {
                    std::array<std::array<Colour, 4>, 4> source;
                    for (unsigned j = 0; j < 4; ++j)
                    {
                        const auto row = std::clamp(y + j, 2u, height + 1) - 2;
                        for (unsigned i = 0; i < 4; ++i)
                        {
                            const auto column = std::clamp(x + i, 2u, width + 1) - 2;
                            source[j][i] = Expand(pixels[row * width + column]);
                        }
                    }
                    const Cell cell(source[1][1], source[1][2], source[2][1], source[2][2]);
                    for (unsigned j = y ? 0 : Scale / 2; j < (y == height ? Scale / 2 : Scale); ++j)
                    {
                        const float v = (j + .5f) / Scale;
                        std::array<Colour, 4> line;
                        for (unsigned k = 0; k < 4; ++k)
                            line[k] = Cubic(source[0][k], source[1][k], source[2][k], source[3][k], v);
                        const unsigned row = (y * Scale + j - Scale / 2) * stride;
                        for (unsigned i = x ? 0 : Scale / 2; i < (x == width ? Scale / 2 : Scale); ++i)
                        {
                            const float u = (i + .5f) / Scale;
                            const auto estimate = Cubic(line[0], line[1], line[2], line[3], u);
                            result[row + x * Scale + i - Scale / 2] = cell.Filter(estimate, u, v);
                        }
                    }
                }
            return result;
        }

        /// @param value Linear byte value interpolated by the map builder.
        /// @return Saturated channel value.
        std::uint8_t Byte(float value) noexcept
        {
            return static_cast<std::uint8_t>(std::clamp(value, 0.f, 255.f) + .5f);
        }

        /// @param pixels Native BGRA texture. In weapon shaders alpha is reflectivity.
        /// @param width Width in texels.
        /// @param height Height in texels.
        /// @return De-lit base RGB and specular A, normal AG, roughness B, visibility R.
        /// @note Work in log luminance, within connected regions of similar colour and
        ///       finish. Fit the slow illumination within each region while suppressing
        ///       outliers such as lettering. Never blur isolated parts into a global mean.
        std::array<std::vector<std::uint32_t>, 2> Separate(std::span<const std::uint32_t> pixels, unsigned width, unsigned height)
        {
            const auto count = static_cast<unsigned>(pixels.size());
            std::vector<float> light(count), reference(count), shade(count), high(count), recess(count);
            std::vector<unsigned> regions(count);
            std::vector<unsigned> island;
            std::vector<float> sorted;
            for (unsigned i = 0; i < count; ++i)
            {
                const auto p = Expand(pixels[i]);
                const auto value = (.0722f * p[0] + .7152f * p[1] + .2126f * p[2]) / 255.f;
                light[i] = std::log(.002f + std::pow(value, 2.2f));
                shade[i] = reference[i] = light[i];
            }
            for (unsigned start = 0; start < count; ++start)
            {
                if (regions[start])
                    continue;
                regions[start] = start + 1;
                island.clear();
                island.push_back(start);
                for (unsigned j = 0; j < island.size(); ++j)
                {
                    const unsigned i = island[j];
                    const auto here = std::bit_cast<Pixel>(pixels[i]);
                    const auto visit = [&](unsigned k)
                    {
                        if (regions[k] || light[k] < -5.15f || light[i] < -5.15f || std::abs(light[i] - light[k]) > .62f)
                            return;
                        const auto there = std::bit_cast<Pixel>(pixels[k]);
                        if (std::abs(here.A - there.A) > 66 || std::abs((here.R - here.B) - (there.R - there.B)) > 18)
                            return;
                        regions[k] = start + 1;
                        island.push_back(k);
                    };
                    if (i % width)
                        visit(i - 1);
                    if (i % width + 1 < width)
                        visit(i + 1);
                    if (i >= width)
                        visit(i - width);
                    if (i + width < count)
                        visit(i + width);
                }
                if (island.size() < 24)
                    continue;
                sorted.clear();
                for (const auto i : island)
                    sorted.push_back(light[i]);
                const auto middle = sorted.begin() + static_cast<std::ptrdiff_t>(sorted.size() / 2);
                std::nth_element(sorted.begin(), middle, sorted.end());
                for (const auto i : island)
                    reference[i] = *middle;
            }

            // An edge-aware, separable à trous filter estimates the illumination
            // without carrying colour or brightness across unrelated islands.
            for (unsigned spacing : { 1u, 2u, 4u })
                for (const auto axis : { 1u, width })
                {
                    for (unsigned i = 0; i < count; ++i)
                    {
                        const auto pos = axis == width ? i / width : i % width;
                        const auto length = axis == width ? height : width;
                        const auto step = axis * spacing;
                        float total = 2.f * shade[i], mass = 2.f;
                        const auto add = [&](unsigned k)
                        {
                            if (regions[i] != regions[k])
                                return;
                            const auto delta = shade[k] - shade[i];
                            const float weight = 1.f / (1.f + 1.5f * delta * delta);
                            total += weight * shade[k];
                            mass += weight;
                        };
                        if (pos >= spacing)
                            add(i - step);
                        if (pos + spacing < length)
                            add(i + step);
                        high[i] = total / mass;
                    }
                    shade.swap(high);
                }

            // Closing minus the input keeps narrow seams and stamped characters.
            // A single boundary or broad shadow must not generate a raised bevel.
            for (unsigned pass = 0; pass < 2; ++pass)
                for (unsigned y = 0; y < height; ++y)
                    for (unsigned x = 0; x < width; ++x)
                    {
                        const auto i = y * width + x;
                        float extremum = pass ? high[i] : light[i];
                        for (unsigned v = y - (y != 0); v <= std::min(y + 1, height - 1); ++v)
                            for (unsigned u = x - (x != 0); u <= std::min(x + 1, width - 1); ++u)
                            {
                                const auto k = v * width + u;
                                extremum = pass ? std::min(extremum, high[k]) : std::max(extremum, light[k]);
                            }
                        if (pass)
                            recess[i] = light[i] < -5.75f ? 0.f : std::clamp((extremum - light[i] - .19f) * 1.15f, 0.f, 1.f);
                        else
                            high[i] = extremum;
                    }

            std::array<std::vector<std::uint32_t>, 2> maps;
            for (auto& map : maps)
                map.resize(count);
            for (unsigned y = 0; y < height; ++y)
                for (unsigned x = 0; x < width; ++x)
                {
                    const unsigned i = y * width + x;
                    const auto original = std::bit_cast<Pixel>(pixels[i]);
                    const auto residual = light[i] - shade[i];
                    const auto noise = residual * std::max(0.f, 1.f - std::abs(residual) * 4.f);
                    const float baked = std::clamp(shade[i] - reference[i], -.85f, 1.1f);
                    const float cavity = recess[i];
                    const float visibility = 1.f - .18f * cavity;
                    const float correction = -.88f * baked - .7f * noise + .19f * cavity;
                    const float gain = std::exp(correction / 2.2f);
                    const Pixel base = { Byte(original.B * gain), Byte(original.G * gain), Byte(original.R * gain), original.A };
                    maps[0][i] = std::bit_cast<std::uint32_t>(base);
                    const auto left = i - (x != 0), right = i + (x + 1 < width);
                    const auto top = y ? i - width : i, bottom = y + 1 < height ? i + width : i;
                    const float dx = .24f * (recess[right] - recess[left]);
                    const float dy = .24f * (recess[top] - recess[bottom]);
                    const float scale = 127.5f / std::sqrt(1.f + dx * dx + dy * dy);
                    const float roughness = 178.f - .32f * original.A + 19.f * cavity - 8.f * std::max(baked, 0.f);
                    const Pixel detail = { Byte(roughness), Byte(127.5f + dy * scale), Byte(255.f * visibility), Byte(127.5f + dx * scale) };
                    maps[1][i] = std::bit_cast<std::uint32_t>(detail);
                }
            return maps;
        }

        /// @param colour Independent base colour and specular mask, modified in place.
        /// @param detail Normal, roughness and occlusion map.
        /// @param compressed Pack only the two independent RGB signals needed by the BC3 shader.
        /// @note Match the authored Glock. The title samples only the first image
        ///       for diffuse lighting. Apply local visibility once at assembly.
        void Assemble(std::span<Pixel> colour, std::span<Pixel> detail, bool compressed)
        {
            for (std::size_t i = 0; i < colour.size(); ++i)
            {
                const float gain = std::sqrt(detail[i].R / 255.f);
                auto& p = colour[i];
                p.B = Byte(p.B * gain);
                p.G = Byte(p.G * gain);
                p.R = Byte(p.R * gain);
                // BC3 shares selectors across RGB. Once applied, occlusion must
                // not compete with roughness and normal Y for the two endpoints.
                if (compressed)
                    detail[i].R = detail[i].B;
            }
        }

        /// @param pixels Input channel group, reduced in place.
        /// @param width Level zero width.
        /// @param height Level zero height.
        /// @param levels Number of levels down to the last complete BC3 block row.
        /// @param blocks Whether to use BC3 or BGRA8.
        /// @return Contiguous chain ordered for renderer uploads.
        std::vector<std::byte> Chain(std::span<Pixel> pixels, unsigned width, unsigned height, unsigned levels, bool blocks)
        {
            std::vector<std::byte> result;
            const unsigned size = width * height * (blocks ? 1u : 4u);
            result.reserve((size * 4 + 2) / 3);
            for (unsigned level = 0; level < levels; ++level)
            {
                if (blocks)
                {
                    const auto start = result.size();
                    result.resize(start + width * height);
                    for (unsigned y = 0; y < height; y += 4)
                    {
                        const auto offset = y * width;
                        if (!Blocks::Encode(pixels.subspan(offset, width * 4), std::span(result).subspan(start + offset, width * 4)))
                            return {};
                    }
                }
                else
                {
                    const auto bytes = std::as_bytes(pixels.first(width * height));
                    result.insert(result.end(), bytes.begin(), bytes.end());
                }
                if (level + 1 == levels)
                    break;
                for (unsigned y = 0; y < height; y += 2)
                    for (unsigned x = 0; x < width; x += 2)
                    {
                        const auto i = y * width + x;
                        const auto a = pixels[i], b = pixels[i + 1], c = pixels[i + width], d = pixels[i + width + 1];
                        const auto average = [&](std::uint8_t Pixel::* channel)
                        {
                            return static_cast<std::uint8_t>((a.*channel + b.*channel + c.*channel + d.*channel + 2) / 4);
                        };
                        pixels[y * width / 4 + x / 2] = { average(&Pixel::B), average(&Pixel::G), average(&Pixel::R), average(&Pixel::A) };
                    }
                width /= 2;
                height /= 2;
            }
            return result;
        }
    }

    void WeaponSurface::FillStipple(std::vector<std::uint32_t>& pixels, unsigned width, unsigned height)
    {
        if (!width || !height || width > 512 || height > 512 || width * height != pixels.size())
            return;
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

    void WeaponSurface::ResolveDither(std::span<std::uint32_t> pixels, unsigned width, unsigned height)
    {
        if (width < 4 || height < 4 || width > 512 || height > 512 || width * height > Limit || width * height != pixels.size())
            return;
        const std::vector<std::uint32_t> source(pixels.begin(), pixels.end());
        for (unsigned y = 0; y < height; ++y)
        {
            for (unsigned x = 0; x < width; ++x)
            {
                const auto index = y * width + x;
                auto centre = std::bit_cast<Pixel>(source[index]);
                if (!centre.A || centre.A == 255)
                    continue;
                // A centred four-wide box has weights 1,2,2,2,1. Each phase
                // of the repeating mask then contributes exactly once.
                unsigned sum = 0, weight = 0, sides = 0;
                for (unsigned row = y - std::min(y, 2u); row <= std::min(height - 1, y + 2); ++row)
                {
                    for (unsigned col = x - std::min(x, 2u); col <= std::min(width - 1, x + 2); ++col)
                    {
                        const auto p = std::bit_cast<Pixel>(source[row * width + col]);
                        // One four-bit code is 17. Reject different finishes,
                        // material boundaries and fully clear or opaque texels.
                        if (!p.A || p.A == 255 || std::abs(p.A - centre.A) > 17 ||
                            std::max({ std::abs(p.R - centre.R), std::abs(p.G - centre.G), std::abs(p.B - centre.B) }) > 20)
                            continue;
                        const unsigned w = (std::abs(int(col) - int(x)) == 2 ? 1 : 2) * (std::abs(int(row) - int(y)) == 2 ? 1 : 2);
                        sum += w * p.A;
                        weight += w;
                        if (p.A != centre.A)
                            sides |= unsigned(col < x) | unsigned(col > x) << 1 | unsigned(row < y) << 2 | unsigned(row > y) << 3;
                    }
                }
                // A single step between two neighbouring plates does not
                // alternate on both sides. Preserve the boundary as authored.
                if (sides == 15)
                {
                    centre.A = static_cast<std::uint8_t>((sum + weight / 2) / weight);
                    pixels[index] = std::bit_cast<std::uint32_t>(centre);
                }
            }
        }
    }

    WeaponSurface WeaponSurface::Refine(std::span<const std::uint32_t> pixels, unsigned width, unsigned height, bool compressed)
    {
        if (!std::has_single_bit(width) || !std::has_single_bit(height) || width < 4 || height < 4 || width > 512 || height > 512 ||
            width * height > Limit || pixels.size() != width * height)
            return {};
        WeaponSurface result;
        result.Width = width * Scale;
        result.Height = height * Scale;
        result.Levels = std::bit_width(std::min(result.Width, result.Height)) - 2;
        result.Compressed = compressed;
        const auto maps = Separate(pixels, width, height);
        auto expanded = Enlarge(maps[0], width, height);
        auto detail = Enlarge(maps[1], width, height);
        Assemble(expanded, detail, compressed);
        result.Colour = Chain(expanded, result.Width, result.Height, result.Levels, false);
        result.Detail = Chain(detail, result.Width, result.Height, result.Levels, compressed);
        return result;
    }
}
