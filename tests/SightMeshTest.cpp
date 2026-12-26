#include <gameplay/SightMesh.hpp>
#include <runner/tests/Suite.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

namespace
{
    using gameplay::SightMesh;

    /// @param bytes Input that must stay byte-identical.
    /// @return Whether the patch was declined without modifying the input.
    bool Untouched(std::vector<std::byte>& bytes)
    {
        const auto original = bytes;
        return SightMesh::Open(bytes).empty() && original == bytes;
    }

    /// @param file Local first-person weapon file from a USA or EU disc.
    /// @return Whether the draw still addresses its own vertices and the sights line up.
    bool CheckModel(const char* file)
    {
        std::ifstream input(file, std::ios::binary | std::ios::ate);
        const auto size = static_cast<std::size_t>(input.tellg());
        if (!input || !SightMesh::MatchesSize(size))
            return false;
        std::vector<std::byte> bytes(size);
        input.seekg(0);
        if (!input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)))
            return false;
        std::uint64_t key;
        std::memcpy(&key, bytes.data() + 16, sizeof(key));

        if (key == *black::ResourceKey::Encode("BG1_SHG") || key == *black::ResourceKey::Encode("BG1_SH5"))
        {
            // Check that only the stock moves and both hinges retain their dimensions.
            const bool silver = key == *black::ResourceKey::Encode("BG1_SH5");
            constexpr unsigned Start = 0x117D0, Vertex = 36;
            const unsigned plate = silver ? 2683 : 1247, arm = silver ? 3749 : 987;
            const auto original = bytes;
            for (unsigned i : { plate, arm })
            {
                bytes[Start + i * Vertex] ^= std::byte{ 1 };
                if (!Untouched(bytes))
                    return false;
                bytes = original;
            }
            if (SightMesh::Open(bytes).empty() || !Untouched(bytes))
                return false;
            const unsigned gap = silver ? 84 : 3423;
            std::uint16_t count;
            std::uint32_t strip;
            std::memcpy(&count, bytes.data() + 0x11770 + 36, 2);
            std::memcpy(&strip, bytes.data() + 0x11770 + 40, 4);
            if (count != 7388 || strip + 0x11770 != Start + gap * Vertex)
                return false;
            for (unsigned i = 0; i < count; ++i)
            {
                std::uint16_t index;
                std::memcpy(&index, bytes.data() + Start + gap * Vertex + i * 2, 2);
                if (i < 5156)
                {
                    if (std::memcmp(&index, original.data() + (silver ? 0x3D330 : 0x3D300) + i * 2, 2))
                        return false;
                }
                else if (i > 5156 && (index < gap + 1024 || index >= gap + 1436))
                    return false;
            }
            for (unsigned i = 0; i < (silver ? 4973u : 4972u); ++i)
            {
                if (i >= gap && i < gap + 1465)
                    continue;
                const auto offset = Start + i * Vertex;
                const bool butt = i >= plate && i < plate + 247;
                const bool stock = silver ? i >= arm : i >= arm && i < 2458;
                if (!(butt || stock))
                {
                    if (std::memcmp(original.data() + offset, bytes.data() + offset, Vertex))
                        return false;
                    continue;
                }
                std::array<float, 3> before, after;
                std::memcpy(before.data(), original.data() + offset, sizeof(before));
                std::memcpy(after.data(), bytes.data() + offset, sizeof(after));
                if (after[1] > .05f || after[2] > -.04f || (!butt && after[0] != before[0]) || (butt && after[2] > -.23f))
                    return false;
                if (!butt && std::abs(std::hypot(before[1] - .0333f, before[2] + .0613f) - std::hypot(after[1] - .0333f, after[2] + .0613f)) > .000001f)
                    return false;
            }
            return true;
        }

        /// Draw locations and valid index range for each retail mesh.
        struct Draw
        {
            std::uint64_t Key;   ///< First-person resource.
            unsigned Batch;      ///< Vertex stream header.
            unsigned DrawOffset; ///< Strip header.
            unsigned Start;      ///< Original vertex base.
            unsigned Strip;      ///< Original index offset from the vertex base.
            unsigned Original;   ///< Number of original indices.
            unsigned Length;     ///< Number of patched indices.
            unsigned First;      ///< First usable vertex.
            unsigned End;        ///< Vertex limit.
            unsigned Rear;       ///< Vertex to corrupt for the replacement test.
            unsigned Front;      ///< Optional second vertex to corrupt.
        };

        constexpr Draw Draws[] = {
            { *black::ResourceKey::Encode("BG1_MP1"), 0x23110, 0x23150, 0x231B0, 0x36810, 7042, 7294, 1305, 6201, 4472, 0 },
            { *black::ResourceKey::Encode("BG1_MP5"), 0x1312C, 0x13180, 0x4B0B0, 0x36810, 7042, 7294, 1305, 6201, 4472, 0 },
            { *black::ResourceKey::Encode("BG1_AK1"), 0x23B2C, 0x23B80, 0x55090, 0x2FE00, 5878, 6008, 1385, 5447, 3644, 3043 },
            { *black::ResourceKey::Encode("BG1_AK5"), 0x13B2C, 0x13B80, 0x45090, 0x2FE00, 5878, 6008, 1385, 5447, 3644, 3043 },
            { *black::ResourceKey::Encode("BG1_ASR"), 0x23D30, 0x23D70, 0x23DD0, 0x35730, 6856, 6886, 1445, 6081, 3970, 4564 },
            { *black::ResourceKey::Encode("BG1_AS5"), 0x13D4C, 0x13DA0, 0x4ABD0, 0x35730, 6856, 6886, 1445, 6081, 3970, 4564 },
            { *black::ResourceKey::Encode("BG1_M16"), 0x23E30, 0x23E70, 0x23ED0, 0x2F230, 5679, 5932, 1024, 5363, 2963, 0 },
            { *black::ResourceKey::Encode("BG1_M45"), 0x13E30, 0x13E70, 0x13ED0, 0x2F230, 5679, 5932, 1024, 5363, 2963, 0 },
            { *black::ResourceKey::Encode("BG1_BNS"), 0x27F4C, 0x27FA0, 0x604C0, 0x36E10, 6966, 7218, 0, 6244, 2500, 0 },
            { *black::ResourceKey::Encode("BG1_P90"), 0x226CC, 0x22720, 0x4AE30, 0x27000, 4985, SightMesh::Equipped, 1024, 4437, 3338, 0 },
            { *black::ResourceKey::Encode("BG1_P95"), 0x126B0, 0x126F0, 0x12750, 0x27000, 4985, SightMesh::Equipped, 1024, 4437, 3338, 0 },
        };
        const auto* model = std::ranges::find(Draws, key, &Draw::Key);
        if (model == std::end(Draws))
            return false;
        const auto batch = model->Batch, draw = model->DrawOffset, start = model->Start;
        const bool rifle = model->Original == 5878;
        constexpr std::size_t Stride = 36;
        const auto read = [&]<typename T>(std::size_t offset, T& value)
        {
            std::memcpy(&value, bytes.data() + offset, sizeof(value));
        };
        // A replacement model with the original name and size must survive.
        const auto altered = [&](unsigned index)
        {
            bytes[start + index * Stride] ^= std::byte{ 1 };
            const bool kept = Untouched(bytes);
            bytes[start + index * Stride] ^= std::byte{ 1 };
            return kept;
        };
        if (!altered(model->Rear) || (model->Front && !altered(model->Front)))
            return false;
        if (SightMesh::Open(bytes).empty() || !Untouched(bytes))
            return false;

        std::uint32_t vertices, indices;
        std::uint16_t count;
        read(batch + 4, vertices);
        read(draw + 40, indices);
        read(draw + 36, count);
        const bool bonus = model->Original == 6966;
        const auto strip = start + (bonus ? 4648 * Stride : 0);
        if (count != model->Length || draw + indices != strip || batch + vertices != start + (bonus ? 0 : 1024 * Stride) ||
            strip + count * 2 > strip + 1024 * Stride)
            return false;
        for (unsigned i = 0; i < count; ++i)
        {
            std::uint16_t index;
            read(strip + i * 2, index);
            const auto offset = batch + vertices + index * Stride;
            if (offset < start + model->First * Stride || offset >= start + model->End * Stride)
                return false;
            const bool replaced = rifle ? (i >= 3136 && i < 3148) || (i >= 3160 && i < 3169) || (i >= 3248 && i < 3254) ||
                                              (i >= 4145 && i < 4162) || (i >= 4173 && i < 4178)
                                        : (model->Original == 7042 && i >= 3780 && i <= 3806) ||
                                              (model->Original == 5679 && i >= 3935 && i < 3965) ||
                                              (bonus && i >= 3893 && i < 3923);
            if (bonus && index >= 4648 && index < 5672)
                return false;
            if (i < model->Original && !replaced)
            {
                std::uint16_t original;
                read(start + model->Strip + i * 2, original);
                if (offset != start + original * Stride)
                    return false;
            }
        }
        const auto position = [&](unsigned index)
        {
            std::array<float, 3> point;
            read(start + index * Stride, point);
            return point;
        };
        if (model->Original == 5679 || bonus)
        {
            const auto& center = bonus ? SightMesh::BonusRear : SightMesh::M16Rear;
            for (unsigned j = 0; j < 42; ++j)
            {
                const auto p = position((bonus ? 5672 : 1024) + j);
                if (p[2] != center[2] || std::abs(std::hypot(p[0] - center[0], p[1] - center[1]) - .001f) > .000001f)
                    return false;
            }
            return true;
        }
        if (model->Original == 4985)
        {
            // Each bevel and mount face must sample an area of the rail
            // texture. Collapsed coordinates turn the whole face flat.
            for (unsigned i = 0; i < 7 * 8 + 5 * 6; ++i)
            {
                std::array<std::array<float, 2>, 4> uv;
                for (unsigned j = 0; j < 4; ++j)
                {
                    read(batch + vertices + (4 * i + j) * Stride + 28, uv[j]);
                    if (!(uv[j][0] >= 0.f && uv[j][0] <= 1.f && uv[j][1] >= -1.f && uv[j][1] <= 0.f))
                        return false;
                }
                if (uv[0][0] == uv[1][0] || uv[0][1] == uv[2][1] ||
                    uv[3][0] != uv[1][0] || uv[3][1] != uv[2][1])
                    return false;
            }
            // Both openings share the optical axis and leave the centre clear.
            for (const unsigned i : { 1024u, 1216u })
            {
                const auto p = position(i);
                if (std::abs(p[0] - SightMesh::Window[0] + SightMesh::Width) > .000001f ||
                    std::abs(p[2] - SightMesh::Window[2] - (i == 1024 ? 0.f : SightMesh::Tunnel)) > .000001f)
                    return false;
            }
            return true;
        }
        if (model->Original == 6856)
        {
            for (unsigned i : { 3957u, 3972u, 4024u, 4039u })
            {
                const auto p = position(i);
                if (std::abs(std::hypot(p[0], p[1] - SightMesh::G36CRear[1]) - .00112f) > .000001f)
                    return false;
            }
            const auto left = position(1446), right = position(1448);
            return left[1] == SightMesh::G36CFront[1] && right[1] == left[1] && left[2] == SightMesh::G36CFront[2] &&
                   std::abs(.5f * (left[0] + right[0]) - SightMesh::G36CFront[0]) < .000001f;
        }
        if (rifle)
        {
            // The two rims must clear the entire post. Both ends of the
            // blade need a flat top centred on the original aim point.
            for (unsigned side = 0; side < 2; ++side)
            {
                const auto left = position(1446 + side * 4);
                const auto right = position(1448 + side * 4);
                if (left[1] != SightMesh::AKFront[1] || left[1] != right[1] || right[0] - left[0] < .0015f ||
                    std::abs(.5f * (left[0] + right[0]) - SightMesh::AKFront[0]) > .000001f)
                    return false;
                for (unsigned i = 0; i < 15; ++i)
                {
                    const auto point = position(1385 + side * 15 + i);
                    const auto opposite = position(1385 + side * 15 + 14 - i);
                    if (std::abs(point[0] + opposite[0] - 2.f * SightMesh::AKRear[0]) > .000001f ||
                        std::abs(point[1] - opposite[1]) > .000001f || point[1] < .10019f)
                        return false;
                    if (i > 0 && i < 14 && std::abs(std::hypot(point[0] - SightMesh::AKRear[0], point[1] - .101233f) - .001033f) > .000001f)
                        return false;
                }
            }
            return true;
        }
        for (unsigned i = 0; i < 40; ++i)
        {
            std::array<float, 3> nearPoint, farPoint;
            read(start + (1305 + i) * Stride, nearPoint);
            read(start + (1345 + i) * Stride, farPoint);
            const auto radius = std::hypot(nearPoint[0] - SightMesh::MP5Rear[0], nearPoint[1] - SightMesh::MP5Rear[1]);
            if (!(std::abs(radius - .00145f) < .000001f && nearPoint[0] == farPoint[0] && nearPoint[1] == farPoint[1] && nearPoint[2] < farPoint[2]))
                return false;
        }
        return true;
    }
}

/// @param count Argument count including the executable.
/// @param arguments Optional paths to local first-person models.
/// @return Zero if unknown files are preserved and all supplied models pass.
static int Run(int count, char** arguments)
{
    std::vector<std::byte> bytes;
    if (!Untouched(bytes))
        return 1;
    for (const bool silver : { false, true })
    {
        bytes.resize(silver ? 0xB17F7 : 0xC17F7);
        const auto rifle = *black::ResourceKey::Encode(silver ? "BG1_AK5" : "BG1_AK1");
        std::memcpy(bytes.data() + 16, &rifle, sizeof(rifle));
        if (!SightMesh::MatchesSize(bytes.size()) || !Untouched(bytes))
            return 2;
        bytes.resize(silver ? 0xC301C : 0xD201C);
        const auto key = *black::ResourceKey::Encode(silver ? "BG1_MP5" : "BG1_MP1");
        std::memcpy(bytes.data() + 16, &key, sizeof(key));
        if (!SightMesh::MatchesSize(bytes.size()) || !Untouched(bytes))
            return 2;
    }
    for (int i = 1; i < count; ++i)
        if (!CheckModel(arguments[i]))
            return 3;
    return 0;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
