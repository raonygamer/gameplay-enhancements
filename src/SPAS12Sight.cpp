#include <gameplay/SightMesh.hpp>

#include <gameplay/SightStrip.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

namespace gameplay
{
    void SightMesh::RotateStockNormal(std::byte* normal, bool plate) noexcept
    {
        std::uint32_t packed;
        std::memcpy(&packed, normal, sizeof(packed));
        const float ny = float(static_cast<std::int32_t>(packed << 10) >> 21) / 1023.f;
        const float nz = float(static_cast<std::int32_t>(packed) >> 22) / 511.f;
        const auto ry = std::lround(1023.f * (plate ? -nz : -ny));
        const auto rz = std::lround(511.f * (plate ? ny : -nz));
        packed = (packed & 2047u) | (std::uint32_t(ry) & 2047u) << 11 | std::uint32_t(rz) << 22;
        std::memcpy(normal, &packed, sizeof(packed));
    }

    std::uint16_t SightMesh::UnfoldSPAS(std::byte* vertices, std::span<std::uint16_t> indices, unsigned first, bool silver) noexcept
    {
        // The two arms and butt plate are rigid parts of the receiver mesh.
        // Swing both arms about the pin, then turn the plate down on its hinge.
        constexpr float PinY = .0333f, PinZ = -.0613f;
        constexpr float HingeY = .0824f, HingeZ = .1332f;
        constexpr float CenterY = 2.f * PinY - HingeY, CenterZ = 2.f * PinZ - HingeZ;
        constexpr float Offset = -.002f;
        const auto rotate = [&](unsigned begin, unsigned end, bool plate)
        {
            for (unsigned i = begin; i < end; ++i)
            {
                auto* vertex = vertices + i * Stride;
                SightStrip::Point point;
                std::memcpy(point.data(), vertex, sizeof(point));
                if (plate)
                {
                    // The folded cheeks share the width of the arms. Seat
                    // them outside the two arms with clearance at the pin.
                    point[0] += std::copysign(.00465f, point[0]);
                    const float y = point[1];
                    point[1] = CenterY + HingeZ + .011f - point[2];
                    point[2] = CenterZ + Offset + y - HingeY;
                }
                else
                {
                    point[1] = 2.f * PinY - point[1];
                    point[2] = 2.f * PinZ - point[2];
                }
                std::memcpy(vertex, point.data(), sizeof(point));
                RotateStockNormal(vertex + 24, plate);
            }
        };
        if (silver)
        {
            rotate(3749, 4973, false);
            rotate(2683, 2930, true);
        }
        else
        {
            rotate(987, 1247, false);
            rotate(1494, 2458, false);
            rotate(1247, 1494, true);
        }

        // A barrel spans the two cheeks. Concentric bevels catch light at
        // the ends of the pin, where the folded model has no hinge detail.
        constexpr unsigned Sides = 16;
        constexpr float X[] = { -.025f, -.025f, -.024f, -.024f, -.023f, .023f, .024f, .024f, .025f, .025f };
        constexpr float Radius[] = { 0.f, .002f, .003f, .004f, .0048f, .0048f, .004f, .003f, .002f, 0.f };
        constexpr float Axial[] = { -1.f, -1.f, -.8f, -.9f, 0.f, 0.f, .9f, .8f, 1.f, 1.f };
        SightStrip strip{ vertices, indices, SPASCount, first };
        for (unsigned ring = 0; ring < std::size(X); ++ring)
        {
            const float radial = std::sqrt(1.f - Axial[ring] * Axial[ring]);
            for (unsigned i = 0; i < Sides; ++i)
            {
                const float angle = 2.f * std::numbers::pi_v<float> * float(i) / Sides;
                const float y = std::cos(angle), z = std::sin(angle);
                auto* vertex = vertices + strip.Next * Stride;
                std::memcpy(vertex, vertices + (silver ? 2687 : 1251) * Stride, Stride);
                const float position[] = { X[ring] + .0002f, CenterY + y * Radius[ring], CenterZ + .004f + z * Radius[ring] };
                const auto normal = Normal(Axial[ring], radial * y) | std::uint32_t(std::lround(511.f * z * radial)) << 22;
                std::memcpy(vertex, position, sizeof(position));
                std::memcpy(vertex + 24, &normal, sizeof(normal));
                const unsigned next = first + ring * Sides + (i + 1) % Sides;
                if (ring)
                    strip.Quad(strip.Next - Sides, next - Sides, strip.Next, next);
                ++strip.Next;
            }
        }

        // Sweep the arm hook from the heel to a capped end facing the grip.
        constexpr unsigned Around = 12, Bend = 16, Rings = Bend + 5;
        static_assert(Skip + Sides * std::size(X) + Rings * Around <= First);
        constexpr float Bar = .005f, Run = .045f, Drop = .031f;
        const unsigned hook = strip.Next;
        for (unsigned ring = 0; ring < Rings; ++ring)
        {
            const float angle = std::numbers::pi_v<float> * float(std::clamp(ring, 1u, Bend + 1) - 1) / Bend;
            const float y = CenterY - .066f - Drop * std::sin(angle) + (ring == 0 ? .014f : ring > Bend + 1 ? .021f
                                                                                                            : 0.f);
            const float z = CenterZ + Offset + Run * (1.f - std::cos(angle));
            const float tilt = std::atan2(Run * std::sin(angle), Drop * std::cos(angle));
            const bool cap = ring >= Rings - 2;
            for (unsigned i = 0; i < Around; ++i)
            {
                const float phase = 2.f * std::numbers::pi_v<float> * float(i) / Around;
                const float x = std::cos(phase), sy = std::sin(phase) * std::sin(tilt), sz = std::sin(phase) * std::cos(tilt);
                const float radius = ring == Rings - 1 ? 0.f : Bar;
                const float position[] = { x * radius, y + sy * radius, z + sz * radius };
                auto* vertex = vertices + strip.Next * Stride;
                std::memcpy(vertex, vertices + (silver ? 2687 : 1251) * Stride, Stride);
                const auto normal = cap ? Normal(0.f, 1.f) : Normal(x, sy) | std::uint32_t(std::lround(511.f * sz)) << 22;
                std::memcpy(vertex, position, sizeof(position));
                std::memcpy(vertex + 24, &normal, sizeof(normal));
                const unsigned next = hook + ring * Around + (i + 1) % Around;
                if (ring && ring != Rings - 2)
                    strip.Quad(strip.Next - Around, next - Around, strip.Next, next);
                ++strip.Next;
            }
        }
        return static_cast<std::uint16_t>(strip.Length);
    }
}
