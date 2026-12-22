#include <gameplay/MP5Sight.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

namespace
{
    using gameplay::MP5Sight;

    /// @param bytes Input that must stay byte-identical.
    /// @return Whether the patch was declined without modifying the input.
    bool Untouched(std::vector<std::byte>& bytes)
    {
        const auto original = bytes;
        return MP5Sight::Open(bytes).empty() && original == bytes;
    }

    /// @param file Local first-person MP5 file from a USA or EU disc.
    /// @return Whether the draw still addresses its own vertices and both rims agree.
    bool CheckModel(const char* file)
    {
        std::ifstream input(file, std::ios::binary | std::ios::ate);
        const auto size = static_cast<std::size_t>(input.tellg());
        if (!input || !MP5Sight::MatchesSize(size))
            return false;
        std::vector<std::byte> bytes(size);
        input.seekg(0);
        if (!input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)))
            return false;
        const bool silver = size == 0xC301C;
        const std::size_t batch = silver ? 0x1312C : 0x23110;
        const std::size_t draw = silver ? 0x13180 : 0x23150;
        const std::size_t start = silver ? 0x4B0B0 : 0x231B0;
        constexpr std::size_t Stride = 36;
        const auto read = [&]<typename T>(std::size_t offset, T& value)
        {
            std::memcpy(&value, bytes.data() + offset, sizeof(value));
        };
        // A replacement model with the original name and size must survive.
        bytes[start + 4472 * Stride] ^= std::byte{ 1 };
        if (!Untouched(bytes))
            return false;
        bytes[start + 4472 * Stride] ^= std::byte{ 1 };
        if (MP5Sight::Open(bytes).empty() || !Untouched(bytes))
            return false;

        std::uint32_t vertices, indices;
        std::uint16_t count;
        read(batch + 4, vertices);
        read(draw + 40, indices);
        read(draw + 36, count);
        if (count != 7294 || draw + indices != start || start + count * 2 > batch + vertices)
            return false;
        for (unsigned i = 0; i < count; ++i)
        {
            std::uint16_t index;
            read(start + i * 2, index);
            const auto offset = batch + vertices + index * Stride;
            if (offset < start + 1305 * Stride || offset >= start + 6201 * Stride)
                return false;
            if (i < 7042 && (i < 3780 || i > 3806))
            {
                std::uint16_t original;
                read(start + 0x36810 + i * 2, original);
                if (offset != start + original * Stride)
                    return false;
            }
        }
        for (unsigned i = 0; i < 40; ++i)
        {
            std::array<float, 3> nearPoint, farPoint;
            read(start + (1305 + i) * Stride, nearPoint);
            read(start + (1345 + i) * Stride, farPoint);
            const auto radius = std::hypot(nearPoint[0] - MP5Sight::Rear[0], nearPoint[1] - MP5Sight::Rear[1]);
            if (!(std::abs(radius - .00145f) < .000001f && nearPoint[0] == farPoint[0] && nearPoint[1] == farPoint[1] && nearPoint[2] < farPoint[2]))
                return false;
        }
        return true;
    }
}

/// @param count Argument count including the executable.
/// @param arguments Optional paths to local bg1_mp1.db and bg1_mp5.db files.
/// @return Zero if unknown files are preserved and all supplied models pass.
int main(int count, char** arguments)
{
    std::vector<std::byte> bytes;
    if (!Untouched(bytes))
        return 1;
    for (const bool silver : { false, true })
    {
        bytes.resize(silver ? 0xC301C : 0xD201C);
        const auto key = *black::ResourceKey::Encode(silver ? "BG1_MP5" : "BG1_MP1");
        std::memcpy(bytes.data() + 16, &key, sizeof(key));
        if (!MP5Sight::MatchesSize(bytes.size()) || !Untouched(bytes))
            return 2;
    }
    for (int i = 1; i < count; ++i)
        if (!CheckModel(arguments[i]))
            return 3;
    return 0;
}
