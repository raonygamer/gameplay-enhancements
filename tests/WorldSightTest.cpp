#include <gameplay/SightMesh.hpp>
#include <runner/tests/Suite.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <vector>

namespace
{
    using gameplay::SightMesh;
    using Bytes = std::span<const std::byte>;

    /// @tparam T Trivially copyable field.
    /// @param data Model contents.
    /// @param offset Byte offset.
    /// @return Unaligned value.
    template <class T>
    T Read(Bytes data, std::size_t offset)
    {
        T value;
        std::memcpy(&value, data.data() + offset, sizeof(value));
        return value;
    }

    /// @param before Unmodified geometry.
    /// @param after Patched geometry.
    /// @param nearView Whether to check the larger draw.
    /// @return Whether only stock vertices moved, with normals, UVs and visibility intact.
    bool CheckDraw(Bytes before, Bytes after, bool nearView)
    {
        using Point = std::array<float, 3>;
        const auto draw = nearView ? 0x160u : 0x130u;
        const auto start = nearView ? 0xB30u : 0x190u;
        const auto count = nearView ? 406u : 91u;
        const auto high = Read<Point>(after, draw);
        const auto low = Read<Point>(after, draw + 16);
        const auto centre = Read<Point>(after, 0);
        const auto radius = Read<float>(after, 12);
        if (low[2] > -.22f || low[2] < -.24f || high[2] < .7f || radius > .57f)
            return false;
        unsigned moved = 0;
        for (unsigned i = 0; i < count; ++i)
        {
            const auto offset = start + i * 24;
            const auto point = Read<Point>(after, offset);
            const auto changed = point != Read<Point>(before, offset);
            const bool stock = nearView ? (i >= 173 && i < 197) || (i >= 230 && i < 262) || i >= 374 : i >= 37 && i < 61;
            if (changed != stock || (changed && point[2] > .003f))
                return false;
            moved += changed;
            if (std::memcmp(before.data() + offset + 16, after.data() + offset + 16, 8))
                return false;
            const auto n = Read<std::uint32_t>(after, offset + 12);
            const auto prior = Read<std::uint32_t>(before, offset + 12);
            if ((n & 2047u) != (prior & 2047u) || (!changed && n != prior))
                return false;
            float squared = 0.f;
            for (unsigned axis = 0; axis < 3; ++axis)
            {
                if (!(point[axis] >= low[axis] && point[axis] <= high[axis]))
                    return false;
                const float delta = point[axis] - centre[axis];
                squared += delta * delta;
            }
            if (!(squared <= radius * radius))
                return false;
        }
        return moved == (nearView ? 88 : 24);
    }

    /// @param path Local guns.bin containing a SPAS-12.
    /// @return Whether both strips were updated exactly once without touching other models.
    bool CheckBundle(const char* path)
    {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (!input || input.tellg() < 8 || input.tellg() > 4 * 1024 * 1024)
            return false;
        std::vector<std::byte> bytes(static_cast<std::size_t>(input.tellg()));
        input.seekg(0);
        if (!input.read(reinterpret_cast<char*>(bytes.data()), bytes.size()))
            return false;
        const auto old = bytes;
        const auto start = Read<std::uint32_t>(bytes, 4);
        const auto end = Read<std::uint32_t>(bytes, 0);
        if (start >= end || end > bytes.size())
            return false;
        auto geometry = std::span(bytes).subspan(start, end - start);
        const auto mesh = SightMesh::OpenWorld(geometry);
        if (mesh.size() < 0x3140 || !SightMesh::OpenWorld(geometry).empty())
            return false;
        const auto address = static_cast<std::size_t>(mesh.data() - bytes.data());
        const auto original = Bytes(old).subspan(address, mesh.size());
        if (!CheckDraw(original, mesh, false) || !CheckDraw(original, mesh, true))
            return false;
        std::ranges::copy(original, mesh.begin());
        if (old != bytes)
            return false;
        mesh[0xB30] ^= std::byte{ 1 };
        const auto unknown = bytes;
        return SightMesh::OpenWorld(geometry).empty() && bytes == unknown;
    }
}

/// @param count Number of arguments.
/// @param arguments Optional local stage model bundles containing the shotgun.
/// @return Zero on success.
static int Run(int count, char** arguments)
{
    std::array<std::byte, 64> data = {};
    if (!SightMesh::OpenWorld({}).empty() || !SightMesh::OpenWorld(data).empty())
        return 1;
    constexpr auto Key = *black::ResourceKey::Encode("BG1_SHG_LOD");
    data[8] = std::byte{ 1 };
    data[12] = std::byte{ 16 };
    std::memcpy(data.data() + 16, &Key, sizeof(Key));
    data[24] = std::byte{ 32 };
    const auto old = data;
    if (!SightMesh::OpenWorld(data).empty() || data != old)
        return 2;
    for (int i = 1; i < count; ++i)
        if (!CheckBundle(arguments[i]))
            return 3;
    return 0;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
