#include <gameplay/GlockMesh.hpp>

#include <algorithm>
#include <cstring>
#include <vector>

/// @param argc Number of arguments including the executable.
/// @param argv Path to the packaged subdivision data follows the executable.
/// @return Zero when the strip contains every refined face and declines an unrelated skinned draw.
int main(int argc, char** argv)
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

    runner::render::DrawCall draw{};
    draw.Count = mesh.OriginalCount;
    draw.Pipeline.PrimitiveTopology = runner::render::Topology::TriangleStrip;
    draw.Pipeline.BindingCount = 1;
    draw.Pipeline.Bindings[0].Stride = 36;
    draw.Indices = mesh.Indices().first(mesh.OriginalCount * 2);
    draw.Vertices[0] = mesh.Vertices().first(2636 * 36);
    if (mesh.Prepare(draw))
        return 5;
    return 0;
}
