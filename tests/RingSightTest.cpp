#include <gameplay/RingSight.hpp>
#include <gameplay/SightMesh.hpp>
#include <runner/tests/Suite.hpp>

#include <cmath>

/// @return Zero when the reticle follows the sight axis and the visible pane survives culling.
static int Run()
{
    using gameplay::RingSight;
    using gameplay::SightMesh;
    RingSight lens;
    std::array<RingSight::Vector, foundry::host::shader::nv2a::ConstantRegisters> rows{};
    if (lens.Project(rows))
        return 1;
    rows[10][0] = -1.5f;
    rows[11][1] = 2.f;
    rows[12][2] = rows[13][2] = 1.f;
    rows[12][3] = -.01f;
    for (unsigned i = 0; i < 3; ++i)
    {
        rows[135 + i][i] = 1.f;
        rows[135 + i][3] = -SightMesh::Window[i];
    }
    rows[137][3] += .17f;
    if (!lens.Project(rows) || std::abs(lens.View[2] - .17f) > .000001f)
        return 2;

    const auto mark = [&](unsigned i)
    {
        return lens.Center[i] - lens.Right[i] * lens.View[0] / lens.Lens[0] - lens.Up[i] * lens.View[1] / lens.Lens[1];
    };
    // Move the eye, then the housing. The mark moves across the glass
    // and still projects onto the sight direction at infinity.
    for (const float x : { -.005f, 0.f, .005f })
    {
        rows[10][3] = -1.5f * x;
        rows[136][3] = .002f - SightMesh::Window[1];
        if (!lens.Project(rows) || std::abs(lens.View[0] - x) > .000001f || std::abs(lens.View[1] - .002f) > .000001f)
            return 3;
        for (unsigned i = 0; i < 2; ++i)
            if (std::abs(mark(i)) > .000001f)
                return 4;
    }
    rows[10][3] = 0.f;
    // Pitch and yaw move the projected mark with the barrel. A sideways
    // kick at the same angle moves only the housing relative to the mark.
    for (const float yaw : { -.024f, .024f })
    {
        for (const float pitch : { -.018f, .018f })
        {
            const float c = std::cos(yaw), s = std::sin(yaw);
            const float a = std::cos(pitch), b = std::sin(pitch);
            auto recoil = rows;
            recoil[135] = { c, s * b, s * a, 0.f };
            recoil[136] = { 0.f, a, -b, 0.f };
            recoil[137] = { -s, c * b, c * a, .17f };
            for (unsigned i = 135; i <= 137; ++i)
                for (unsigned j = 0; j < 3; ++j)
                    recoil[i][3] -= recoil[i][j] * SightMesh::Window[j];
            for (const float kick : { -.003f, .003f })
            {
                recoil[10][3] = kick;
                if (!lens.Project(recoil))
                    return 9;
                if (std::abs(mark(0) / mark(3) + 1.5f * s / c) > .000001f ||
                    std::abs(mark(1) / mark(3) + 2.f * b / (c * a)) > .000001f)
                    return 10;
            }
        }
    }
    rows[135][3] = .1f;
    // At the hip the body blocks the distant scene, but light still
    // catches the rear coating. Cull it once the whole pane is offscreen.
    if (!lens.Project(rows) || lens.View[0] < .09f)
        return 5;
    rows[135][3] = .3f;
    if (lens.Project(rows))
        return 8;
    rows[135][3] = 0.f;
    rows[137][3] = -.1f;
    if (lens.Project(rows))
        return 6;
    rows[137][3] = .2f;
    rows[136][1] = 0.f;
    if (lens.Project(rows))
        return 7;
    return 0;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
