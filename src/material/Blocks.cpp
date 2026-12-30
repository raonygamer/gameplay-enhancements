#include <gameplay/material/Blocks.hpp>

#include <algorithm>
#include <cstring>

namespace gameplay::material
{
    namespace
    {
        /// @param pixel BGRA source colour.
        /// @return Nearest RGB565 endpoint.
        std::uint16_t RGB565(const Pixel& pixel) noexcept
        {
            return static_cast<std::uint16_t>(((pixel.R * 31 + 127) / 255 << 11) | ((pixel.G * 63 + 127) / 255 << 5) | ((pixel.B * 31 + 127) / 255));
        }

        /// @param endpoints Packed colour in the block.
        /// @return Endpoint decoded to eight bits per channel.
        Pixel Expand(unsigned endpoints) noexcept
        {
            const auto b = endpoints & 31;
            const auto g = (endpoints >> 5) & 63;
            const auto r = endpoints >> 11;
            return { static_cast<std::uint8_t>((b << 3) | (b >> 2)), static_cast<std::uint8_t>((g << 2) | (g >> 4)),
                     static_cast<std::uint8_t>((r << 3) | (r >> 2)), 255 };
        }

        /// @param block Four rows folded into one block.
        /// @param out Destination for 16 BC3 bytes.
        /// @note Select actual endpoints along the greatest colour range. This keeps
        /// the independent surface channels from taking on nonexistent combinations.
        void EncodeBlock(const std::array<Pixel, 16>& block, std::byte* out) noexcept
        {
            constexpr std::array<unsigned, 8> Alpha = { 1, 7, 6, 5, 4, 3, 2, 0 };
            constexpr std::array<unsigned, 4> Colour = { 0, 2, 3, 1 };
            Pixel lo = block[0], hi = lo;
            for (auto v : block)
            {
                lo = { std::min(lo.B, v.B), std::min(lo.G, v.G), std::min(lo.R, v.R), std::min(lo.A, v.A) };
                hi = { std::max(hi.B, v.B), std::max(hi.G, v.G), std::max(hi.R, v.R), std::max(hi.A, v.A) };
            }

            const auto rb = hi.B - lo.B, rg = hi.G - lo.G, rr = hi.R - lo.R;
            const auto channel = [=](Pixel p)
            {
                if (rg >= rb && rg >= rr)
                    return p.G;
                return rb >= rr ? p.B : p.R;
            };
            auto first = block[0], last = first;
            for (auto v : block)
            {
                if (channel(v) < channel(first))
                    first = v;
                if (channel(v) > channel(last))
                    last = v;
            }
            const auto e0 = RGB565(first);
            const auto e1 = RGB565(last);
            const auto a = Expand(e0), b = Expand(e1);
            const int dr = b.R - a.R, dg = b.G - a.G, db = b.B - a.B;
            const auto range = dr * dr + dg * dg + db * db;
            const auto colourScale = 3.f / std::max(range, 1);
            const auto alphaScale = 7.f / std::max(hi.A - lo.A, 1);
            std::uint64_t mask = hi.A | (lo.A << 8);
            std::uint32_t selectors = 0;
            for (unsigned i = 0; i < block.size(); ++i)
            {
                const auto p = block[i];
                const int projection = (p.R - a.R) * dr + (p.G - a.G) * dg + (p.B - a.B) * db;
                const auto pick = std::clamp(static_cast<int>(projection * colourScale + .5f), 0, 3);
                selectors |= Colour[pick] << (i * 2);
                const auto alpha = static_cast<unsigned>((p.A - lo.A) * alphaScale + .5f);
                mask |= std::uint64_t(Alpha[alpha]) << (16 + 3 * i);
            }
            std::memcpy(out, &mask, 8);
            std::memcpy(out + 8, &e0, 2);
            std::memcpy(out + 10, &e1, 2);
            std::memcpy(out + 12, &selectors, 4);
        }
    }

    bool Blocks::Encode(std::span<const Pixel> pixels, std::span<std::byte> output) noexcept
    {
        static_assert(sizeof(Pixel) == 4);
        if (pixels.empty() || pixels.size() % 16 || pixels.size() != output.size())
            return false;
        const auto width = pixels.size() / 4;
        for (std::size_t x = 0; x < width; x += 4)
        {
            std::array<Pixel, 16> block;
            for (unsigned y = 0; y < 4; ++y)
                std::copy_n(pixels.data() + y * width + x, 4, block.begin() + y * 4);
            EncodeBlock(block, output.data() + x * 4);
        }
        return true;
    }
}
