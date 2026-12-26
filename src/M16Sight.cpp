#include <gameplay/SightMesh.hpp>

#include <gameplay/SightStrip.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gameplay
{
    std::uint16_t SightMesh::RoundM16(std::byte* vertices, std::span<std::uint16_t> indices, unsigned first, bool bonus) noexcept
    {
        // Both rear sights use a seven-sided hole inside a fourteen-sided
        // rim. Keep the rim, centre and 1 mm radius of the original peep.
        constexpr unsigned Outer[] = { 2944, 2942, 2948, 2951, 2922, 2920, 2928, 2931, 2933, 2938, 2941, 2958, 2956, 2961 };
        constexpr unsigned Steps = 3 * std::size(Outer);
        const unsigned shift = bonus ? 463 : 0;
        const unsigned start = bonus ? 3893 : 3935;
        const unsigned count = bonus ? BonusCount : M16Count;
        std::fill_n(indices.begin() + start, 30, indices[start]);
        SightStrip strip{ vertices, indices, count, first };
        const auto& center = bonus ? BonusRear : M16Rear;
        // Pair the new lip with matching points on the existing rim.
        // Reusing the seven original normals leaves shiny radial spokes.
        static_assert(Skip + 2 * Steps <= First);
        for (unsigned i = 0; i < Steps; ++i)
        {
            const float angle = 2.f * std::numbers::pi_v<float> * float(i) / Steps;
            const float x = std::sin(angle), y = std::cos(angle);
            const unsigned a = Outer[i / 3] - shift;
            const unsigned b = Outer[(i / 3 + 1) % std::size(Outer)] - shift;
            SightStrip::Point from, to;
            std::memcpy(from.data(), vertices + a * Stride, sizeof(from));
            std::memcpy(to.data(), vertices + b * Stride, sizeof(to));
            const auto point = [&](unsigned index, SightStrip::Point p)
            {
                auto* vertex = vertices + index * Stride;
                std::memcpy(vertex, vertices + a * Stride, Stride);
                std::memcpy(vertex, p.data(), sizeof(p));
                const auto normal = Normal(-.553f * x, -.553f * y) | (std::uint32_t(-426) << 22);
                std::memcpy(vertex + 24, &normal, sizeof(normal));
                const float uv[] = { .5023f + 4.45f * (p[0] - center[0]), -.5176f - 5.72f * (p[1] - center[1]) };
                std::memcpy(vertex + 28, uv, sizeof(uv));
            };
            point(first + i, { center[0] + .001f * x, center[1] + .001f * y, center[2] });
            for (unsigned j = 0; j < 3; ++j)
                from[j] = std::lerp(from[j], to[j], float(i % 3) / 3.f);
            point(first + Steps + i, from);
            const unsigned next = first + (i + 1) % Steps;
            strip.Quad(first + Steps + i, next + Steps, first + i, next);
        }
        return static_cast<std::uint16_t>(strip.Length);
    }
}
