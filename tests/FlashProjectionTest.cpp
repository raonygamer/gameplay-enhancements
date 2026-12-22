#include <gameplay/FlashProjection.hpp>

#include <cmath>
#include <cstdio>
#include <limits>
#include <utility>

namespace
{
    using gameplay::FlashProjection;

    int failures = 0;

    /// @param condition Result to check.
    /// @param message Behaviour expected from the projection.
    void Check(bool condition, const char* message)
    {
        if (!condition)
        {
            std::fprintf(stderr, "FAIL: %s\n", message);
            ++failures;
        }
    }

    /// @param size Half extent from the definition, before BLACK's scale.
    /// @return Centred perspective transform of a first-person flash.
    FlashProjection::Transform Plane(float size)
    {
        const float half = size * .2f;
        return { { { half, 0, 0, 0 }, { 0, -half, 0, 0 }, { 0, 0, half, .92f }, { 0, 0, half, 1 } } };
    }
}

int main()
{
    const auto heavy = FlashProjection::Project(Plane(2.f), 2, 50, 1234);
    const auto small = FlashProjection::Project(Plane(.7f), 2, 25, 1234);
    Check(heavy && small && std::abs(heavy->Shape[0] * .7f - small->Shape[0] * 2.f) < .00001f, "M249 and Uzi keep the title's size ratio");
    Check(heavy && small && heavy->Origin[3] == 2.f * small->Origin[3], "stage alpha is retained");
    Check(heavy && heavy->Shape[2] == 0 && heavy->Shape[3] == 0, "sights point down the barrel");

    FlashProjection::Transform matrix = { {
        { .2138f, -.0035f, -.0127f, .0659f },
        { -.0057f, -.3807f, .0111f, -.0377f },
        { .0108f, .0052f, .1796f, .6471f },
        { .0108f, .0052f, .1796f, .7271f },
    } };
    const auto first = FlashProjection::Project(matrix, 1, 100, 1234);
    Check(first && first->Origin[0] > 0 && first->Origin[1] > 0 && first->Shape[2] < 0 && first->Shape[3] > 0, "muzzle points toward the sights");
    for (auto& row : matrix)
    {
        std::swap(row[0], row[1]);
        row[0] = -row[0];
    }
    const auto rolled = FlashProjection::Project(matrix, 1, 100, 1234);
    Check(first && rolled && first->Shape == rolled->Shape && first->Pulse == rolled->Pulse, "native texture rotation does not spin the flame");
    Check(first && heavy && first->Pulse[0] == heavy->Pulse[0] && first->Pulse[3] != heavy->Pulse[3], "same seed through expansion");
    const auto next = FlashProjection::Project(matrix, 1, 100, 1235);
    Check(first && next && first->Pulse != next->Pulse, "the next shot varies");
    Check(!FlashProjection::Project(matrix, 3, 50, 1) && !FlashProjection::Project(matrix, 0, 0, 1), "inactive flash");
    Check(!FlashProjection::Project(Plane(0), 0, 1, 1), "empty stage");
    matrix[3][3] = -1;
    Check(!FlashProjection::Project(matrix, 1, 100, 1), "behind the viewer");
    matrix[3][3] = 1;
    matrix[1][2] = std::numeric_limits<float>::quiet_NaN();
    Check(!FlashProjection::Project(matrix, 1, 100, 1), "invalid transform");
    return failures != 0;
}
