#include <gameplay/RingSight.hpp>
#include <gameplay/SightMesh.hpp>

#include <cmath>

/// @return Zero when the reticle stays collimated and the housing clips an off-axis eye.
int main()
{
    using gameplay::RingSight;
    using gameplay::SightMesh;
    RingSight lens;
    std::array<RingSight::Vector, runner::shader::nv2a::ConstantRegisters> rows{};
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

    // Move the eye, then the housing. The mark moves across the glass
    // and still projects onto the sight direction at infinity.
    for (const float x : { -.005f, 0.f, .005f })
    {
        rows[10][3] = -1.5f * x;
        rows[136][3] = .002f - SightMesh::Window[1];
        if (!lens.Project(rows) || std::abs(lens.View[0] - x) > .000001f || std::abs(lens.View[1] - .002f) > .000001f)
            return 3;
        for (unsigned i = 0; i < 2; ++i)
        {
            const float mark = lens.Center[i] - lens.Right[i] * lens.View[0] / lens.Lens[0] - lens.Up[i] * lens.View[1] / lens.Lens[1];
            if (std::abs(mark) > .000001f)
                return 4;
        }
    }
    rows[10][3] = 0.f;
    rows[135][3] = .1f;
    if (lens.Project(rows))
        return 5;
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
