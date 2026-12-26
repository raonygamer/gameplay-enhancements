#include <gameplay/FlashProjection.hpp>
#include <gameplay/FlashTarget.hpp>
#include <runner/tests/Suite.hpp>

#include <foundry/black/ResourceKey.hpp>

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

    /// Replays the viewmodel, offscreen glow and colour-only composite seen before a flash in Tivliz.
    void CheckDepth()
    {
        gameplay::FlashTarget surface;
        const foundry::host::render::PassInfo weapon = {
            .Frame = 432, .Index = 3, .Color = { 21 }, .Depth = { 22 }, .Material = { 24 }, .Size = { 1280, 720 }, .BackBuffer = true, .Sample = { .X = .25f, .Y = -.125f }
        };
        foundry::host::render::PassInfo glow = {
            .Frame = 432, .Index = 20, .Color = { 21 }, .Size = { 1280, 720 }, .BackBuffer = true
        };
        Check(!surface.Resolve(glow), "skip a flash with no depth");
        surface.Observe(weapon);
        const auto direct = surface.Resolve(weapon);
        Check(direct && direct->Depth == weapon.Depth && !direct->Material, "test depth without overwriting material");
        surface.Observe({ .Frame = 432, .Index = 10, .Color = { 29 }, .Depth = { 30 }, .Size = { 160, 90 } });
        surface.Observe(glow);
        const auto composite = surface.Resolve(glow);
        Check(composite && composite->Index == glow.Index && composite->Depth == weapon.Depth && composite->Sample.X == weapon.Sample.X && composite->Sample.Y == weapon.Sample.Y, "restore weapon depth and sample offset after glow");
        auto other = glow;
        other.Color = { 33 };
        Check(!surface.Resolve(other), "reject a different back buffer");
        other = glow;
        other.Size = { 1920, 1080 };
        Check(!surface.Resolve(other), "reject a different raster size");
        ++glow.Frame;
        Check(!surface.Resolve(glow), "never reuse last frame's depth");
    }
}

static int Run()
{
    CheckDepth();
    using gameplay::VentProjection;
    const auto* magnum = VentProjection::Find(*black::ResourceKey::Encode("BG1_MGN"));
    const auto* ak = VentProjection::Find(*black::ResourceKey::Encode("BG1_AK1"));
    const auto* g36 = VentProjection::Find(*black::ResourceKey::Encode("BG1_ASR"));
    Check(magnum && ak && g36 && !VentProjection::Find(*black::ResourceKey::Encode("BG1_SNR")), "only exposed openings get a secondary flash");
    if (!magnum || !ak || !g36)
        return 1;
    const auto port = VentProjection::Project(*ak, Plane(1.f), 0.f, 1.f, 0.f, {});
    const auto slot = VentProjection::Project(*g36, Plane(.9f), 0.f, .9f, 0.f, {});
    Check(!port.Segments && !slot.Segments && std::abs(port.Origin[3] - .444f) < 1.e-5f && std::abs(slot.Origin[3] - .627f) < 1.e-5f, "ports are recessed at their own distances from the muzzle");
    Check(port.Lateral[0] == 0.f && std::abs(port.Lateral[3] - .006f) < 1.e-5f && port.Vertical[1] < 0.f, "the slot runs along the receiver");
    Check(std::abs(port.Origin[1] + .0022f) < 1.e-5f && std::hypot(ak->Right - .42f, ak->Up + .93f + ak->HalfHeight) < 8.55f, "AK glow fits inside the chamber mouth");
    // Two texture rolls and two stage sizes of the same revolver pose.
    const auto straight = VentProjection::Project(*magnum, Plane(.5f), 0.f, .5f, 0.f, {});
    auto spin = Plane(1.f);
    for (auto& row : spin)
    {
        std::swap(row[0], row[1]);
        row[1] = -row[1];
    }
    const auto turned = VentProjection::Project(*magnum, spin, 90.f, 1.f, 0.f, {});
    Check(straight.Segments == 32 && std::abs(straight.Origin[3] - .81331f) < 1.e-5f && straight.Lateral[0] > .03f && std::abs(straight.Origin[1] - .00813f) < 1.e-5f && straight.Vertical[1] < -.01f, "cylinder sits behind the muzzle, jets leave laterally");
    for (int i = 0; i < 4; ++i)
        Check(std::abs(turned.Origin[i] - straight.Origin[i]) < 1.e-5f && std::abs(turned.Lateral[i] - straight.Lateral[i]) < 1.e-5f && std::abs(turned.Vertical[i] - straight.Vertical[i]) < 1.e-5f && std::abs(turned.Axial[i] - straight.Axial[i]) < 1.e-5f, "the gap follows the model through texture rotation and stage changes");
    spin[3][3] += .2f;
    spin[2][3] += .2f;
    const auto extended = VentProjection::Project(*magnum, spin, 90.f, 1.f, .2f, {});
    Check(std::abs(extended.Origin[3] - straight.Origin[3]) < 1.e-5f, "the gap stays put when the muzzle attachment moves");
    black::RenderCamera camera = {};
    camera.NearPlane = .1f;
    camera.FarPlane = 100;
    camera.Projection[0].Direction = { .5f, 0, 0 };
    camera.Projection[1].Direction = { 0, -1, 0 };
    camera.Projection[2].Direction = { .5f, .5f, 1 };
    black::MuzzleTransform gun = {};
    gun.Forward = { 0, 0, -1, 0 };
    gun.Position = { 1, 1, 5, 1 };
    const auto enemy = FlashProjection::Project(FlashProjection::World(camera, gun, 1.5f), 1, 180, 5);
    Check(enemy && std::abs(enemy->Origin[0] - .2f) < 1e-5f && std::abs(enemy->Origin[1] + .4f) < 1e-5f && std::abs(enemy->Origin[2] - 4.9f / 4.995f) < 1e-5f && std::abs(enemy->Shape[0] - .06f) < 1e-5f && std::abs(enemy->Shape[1] - .12f) < 1e-5f && enemy->Shape[2] > 0, "actor shooting towards camera, with world depth");
    gun.Position[2] = .15f;
    Check(!FlashProjection::Project(FlashProjection::World(camera, gun, 1.5f), 1, 180, 5), "bore crosses the eye");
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
    const auto aligned = [](const FlashProjection::Transform& transform)
    {
        const auto draw = FlashProjection::Project(transform, 1, 100, 1234);
        if (!draw)
            return false;
        const auto& [x, y, z, w] = transform;
        const auto& origin = draw->Origin;
        const auto& shape = draw->Shape;
        return std::abs(origin[0] - x[3] / w[3]) < .00001f &&
               std::abs(origin[1] + y[3] / w[3]) < .00001f &&
               std::abs(origin[2] - z[3] / w[3]) < .00001f &&
               std::abs(origin[0] + shape[0] * shape[2] - (x[3] + x[2]) / (w[3] + w[2])) < .00001f &&
               std::abs(origin[1] - shape[1] * shape[3] + (y[3] + y[2]) / (w[3] + w[2])) < .00001f;
    };
    Check(aligned(matrix), "jet starts at the crown and follows the projected bore");
    auto zoomed = matrix;
    for (int i = 0; i < 2; ++i)
        for (auto& component : zoomed[i])
            component *= 2.f;
    Check(aligned(zoomed), "aim applies zoom once to both ends of the jet");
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

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
