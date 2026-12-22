#include <gameplay/SightMesh.hpp>

#include <foundry/black/ResourceKey.hpp>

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

    /// @param file Local first-person MP5 or AK-47 file from a USA or EU disc.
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
        const bool rifle = size == 0xC17F7 || size == 0xB17F7;
        const bool silver = size == 0xC301C || size == 0xB17F7;
        const std::size_t shift = silver ? 0x10000 : 0;
        std::size_t batch = silver ? 0x1312C : 0x23110;
        std::size_t draw = silver ? 0x13180 : 0x23150;
        std::size_t start = silver ? 0x4B0B0 : 0x231B0;
        if (rifle)
        {
            batch = 0x23B2C - shift;
            draw = 0x23B80 - shift;
            start = 0x55090 - shift;
        }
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
        if (rifle ? (!altered(3043) || !altered(3644)) : !altered(4472))
            return false;
        if (SightMesh::Open(bytes).empty() || !Untouched(bytes))
            return false;

        std::uint32_t vertices, indices;
        std::uint16_t count;
        read(batch + 4, vertices);
        read(draw + 40, indices);
        read(draw + 36, count);
        if (count != (rifle ? 6008 : 7294) || draw + indices != start || start + count * 2 > batch + vertices)
            return false;
        for (unsigned i = 0; i < count; ++i)
        {
            std::uint16_t index;
            read(start + i * 2, index);
            const auto offset = batch + vertices + index * Stride;
            if (offset < start + (rifle ? 1385 : 1305) * Stride || offset >= start + (rifle ? 5447 : 6201) * Stride)
                return false;
            const bool replaced = rifle ? (i >= 3136 && i < 3148) || (i >= 3160 && i < 3169) || (i >= 3248 && i < 3254) ||
                                              (i >= 4145 && i < 4162) || (i >= 4173 && i < 4178)
                                        : (i >= 3780 && i <= 3806);
            if (i < (rifle ? 5878 : 7042) && !replaced)
            {
                std::uint16_t original;
                read(start + (rifle ? 0x2FE00 : 0x36810) + i * 2, original);
                if (offset != start + original * Stride)
                    return false;
            }
        }
        if (rifle)
        {
            // The two rims must clear the entire post. Both ends of the
            // blade need a flat top centred on the original aim point.
            for (unsigned side = 0; side < 2; ++side)
            {
                const auto position = [&](unsigned index)
                {
                    std::array<float, 3> point;
                    read(start + index * Stride, point);
                    return point;
                };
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
/// @param arguments Optional paths to the local MP5 and AK-47 first-person models.
/// @return Zero if unknown files are preserved and all supplied models pass.
int main(int count, char** arguments)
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
