#include <gameplay/RingSight.hpp>
#include <gameplay/SightMesh.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay
{
    bool RingSight::Project(const std::array<Vector, foundry::host::shader::nv2a::ConstantRegisters>& constants) noexcept
    {
        // Camera rows c10..13 include camera movement. Compose them with
        // AssualtRifle_Root (c60 + 75) rather than assuming an eye at zero.
        const auto column = [&](unsigned j)
        {
            Vector result;
            for (unsigned i = 0; i < 4; ++i)
            {
                const auto& c = constants[10 + i];
                result[i] = c[0] * constants[135][j] + c[1] * constants[136][j] + c[2] * constants[137][j] + (j == 3 ? c[3] : 0.f);
            }
            return result;
        };
        Right = column(0);
        Up = column(1);
        const auto axis = column(2);
        Center = column(3);
        constexpr auto window = SightMesh::Window;
        for (unsigned i = 0; i < 4; ++i)
            Center[i] += window[0] * Right[i] + window[1] * Up[i] + window[2] * axis[i];
        if (!(Center[3] > .02f))
            return false;

        // The eye has clip x = y = w = 0. Solve these three equations for
        // its displacement from the lens, even during a blended animation.
        const auto det = [](const Vector& a, const Vector& b, const Vector& c)
        {
            return a[0] * (b[1] * c[3] - b[3] * c[1]) +
                   a[1] * (b[3] * c[0] - b[0] * c[3]) +
                   a[3] * (b[0] * c[1] - b[1] * c[0]);
        };
        const float scale = det(Right, Up, axis);
        if (!(std::abs(scale) > .00001f))
            return false;
        const auto& light = constants[5];
        View = { det(Center, Up, axis) / scale, det(Right, Center, axis) / scale, det(Right, Up, Center) / scale,
                 std::clamp(.21f * light[0] + .72f * light[1] + .07f * light[2], 0.f, 1.f) };
        Lens = { SightMesh::Width, SightMesh::Height, SightMesh::Tunnel, .0012f };
        // The glass is still visible when the front opening is occluded.
        // Cull only back views and quads wholly outside the viewport.
        if (!(View[2] > .02f))
            return false;
        for (unsigned i = 0; i < 4; ++i)
        {
            Right[i] *= Lens[0];
            Up[i] *= Lens[1];
        }
        const float farthest = Center[3] + std::abs(Right[3]) + std::abs(Up[3]);
        return std::abs(Center[0]) <= farthest + std::abs(Right[0]) + std::abs(Up[0]) &&
               std::abs(Center[1]) <= farthest + std::abs(Right[1]) + std::abs(Up[1]);
    }
}
