#include <gameplay/GlockMesh.hpp>
#include <runner/tests/Suite.hpp>

#include <algorithm>
#include <cstring>
#include <vector>

/// @param argc Number of arguments including the executable.
/// @param argv Path to the packaged subdivision data follows the executable.
/// @return Zero when the strip contains every refined face and declines an unrelated skinned draw.
static int Run(int argc, char** argv)
{
    gameplay::GlockMesh mesh;
    if (argc != 2 || !mesh.Read(argv[1]) || mesh.Vertices().size() != 26359 * 36)
        return 1;
    std::vector<std::uint16_t> strip(mesh.StripCount);
    if (mesh.Indices().size() != strip.size() * sizeof(std::uint16_t))
        return 2;
    std::memcpy(strip.data(), mesh.Indices().data(), mesh.Indices().size());
    if (std::ranges::max(strip) >= mesh.Vertices().size() / 36)
        return 3;
    unsigned triangles = 0;
    for (std::size_t i = 2; i < strip.size(); ++i)
    {
        const auto a = strip[i - 2], b = strip[i - 1], c = strip[i];
        if (a != b && b != c && a != c)
            ++triangles;
    }
    if (triangles != 2559 * 16)
        return 4;

    foundry::host::render::DrawCall draw{};
    draw.Count = mesh.OriginalCount;
    draw.Pipeline.PrimitiveTopology = foundry::host::render::Topology::TriangleStrip;
    draw.Pipeline.BindingCount = 1;
    draw.Pipeline.Bindings[0].Stride = 36;
    draw.Indices = mesh.Indices().first(mesh.OriginalCount * 2);
    draw.Vertices[0] = mesh.Vertices().first(2636 * 36);
    if (mesh.Prepare(draw))
        return 5;
    constexpr std::uint32_t Gray = 0x66505050;
    const auto plate = [](unsigned x, unsigned y, std::uint32_t pixel)
    {
        gameplay::GlockMesh::PlateSlide(pixel, x, y);
        return pixel;
    };
    const auto slide = plate(12, 8, Gray);
    if (slide == Gray || slide != plate(18, 111, Gray) || slide != plate(6, 29, Gray) || slide != plate(25, 57, Gray))
        return 6;
    if (plate(50, 60, Gray) != Gray || plate(30, 112, Gray) != Gray || plate(7, 35, 0x22040404) != 0x22040404)
        return 7;
    return 0;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run, BRUNNER_TEST_ARGUMENT);
