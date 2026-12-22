#include <gameplay/SightMesh.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <cmath>
#include <cstring>

namespace gameplay
{
    namespace
    {
        /// A retail first-person draw before BLACK relocates the package.
        struct Layout
        {
            std::size_t Size;     ///< Complete file size in bytes.
            std::uint64_t Key;    ///< First-person resource ID.
            unsigned Batch;       ///< Weapon vertex batch header.
            unsigned Draw;        ///< Indexed triangle strip header.
            unsigned Start;       ///< Vertex data offset.
            std::uint64_t Header; ///< Original batch and draw signature.
            std::uint64_t Front;  ///< Front post signature, zero for an unchanged post.
            std::uint64_t Rear;   ///< Drum or leaf signature.
        };

        /// USA and EU levels 04 and 08 for MP5, 00, 01, 05 and 06 for AK-47.
        /// Each finish has its own texture size and batch offsets.
        constexpr Layout Models[] = {
            { 0xD201C, *black::ResourceKey::Encode("BG1_MP1"), 0x23110, 0x23150, 0x231B0, 0x20C28B3115C5B7AFULL, 0, 0x88507257CEEA95E4ULL },
            { 0xC301C, *black::ResourceKey::Encode("BG1_MP5"), 0x1312C, 0x13180, 0x4B0B0, 0xDDDAD805AEADBD64ULL, 0, 0x88507257CEEA95E4ULL },
            { 0xC17F7, *black::ResourceKey::Encode("BG1_AK1"), 0x23B2C, 0x23B80, 0x55090, 0xBE54BADCE9369A5CULL, 0xEAE134E7A44BD8FBULL, 0x5E6EC660858B5DD6ULL },
            { 0xB17F7, *black::ResourceKey::Encode("BG1_AK5"), 0x13B2C, 0x13B80, 0x45090, 0x530F4FC8A4356F5EULL, 0x3EC0B4B246AFD5F5ULL, 0xA8A8B256D64E0130ULL }
        };

        /// @param size Size of a completed read, unique for each supported finish.
        /// @return Candidate layout, or null if the size is unknown.
        const Layout* Find(std::size_t size) noexcept
        {
            for (const auto& model : Models)
                if (model.Size == size)
                    return &model;
            return nullptr;
        }

        /// @param bytes Part of the unrelocated model file.
        /// @return FNV-1a signature of the original data.
        std::uint64_t Fingerprint(std::span<const std::byte> bytes) noexcept
        {
            std::uint64_t hash = 14695981039346656037ULL;
            for (const auto byte : bytes)
                hash = (hash ^ std::to_integer<unsigned>(byte)) * 1099511628211ULL;
            return hash;
        }
    }

    std::uint32_t SightMesh::Normal(float x, float y) noexcept
    {
        const auto component = [](float value)
        {
            return static_cast<std::uint32_t>(std::lround(value * 1023.f)) & 2047u;
        };
        return component(x) | component(y) << 11;
    }

    bool SightMesh::MatchesSize(std::size_t size) noexcept
    {
        return Find(size) != nullptr;
    }

    std::span<std::byte> SightMesh::Open(std::span<std::byte> package) noexcept
    {
        const auto* model = Find(package.size());
        if (!model || reinterpret_cast<std::uintptr_t>(package.data()) % alignof(std::uint16_t))
            return {};
        std::uint64_t key;
        std::memcpy(&key, package.data() + 16, sizeof(key));
        const auto batch = model->Batch, draw = model->Draw, start = model->Start;
        if (key != model->Key || Fingerprint(package.subspan(batch, draw + 48 - batch)) != model->Header)
            return {};

        const bool rifle = model->Front != 0;
        const unsigned count = rifle ? AKCount : MP5Count;
        const auto original = package.subspan(start + (rifle ? 0x2FE00 : 0x36810), count * 2);
        const unsigned rear = rifle ? 3613 : 4416, end = rifle ? 3655 : 4554;
        if (Fingerprint(original) != (rifle ? 0xFE939146628C780CULL : 0x4CEA3C3019898B91ULL) ||
            Fingerprint(package.subspan(start + rear * Stride, (end - rear) * Stride)) != model->Rear ||
            (rifle && Fingerprint(package.subspan(start + 3035 * Stride, 14 * Stride)) != model->Front))
            return {};

        // The weapon and arms have separate copies of the combined vertices.
        // In both weapon draws the first 1465 slots are unused. Store the longer
        // strip before the vertex stream and rebase the indices to keep them disjoint.
        auto* vertices = package.data() + start;
        auto* indices = reinterpret_cast<std::uint16_t*>(vertices);
        std::memcpy(indices, original.data(), original.size());
        const std::span strip(indices, Skip * Stride / sizeof(std::uint16_t));
        const auto length = rifle ? ShapeAK47(vertices, strip) : RoundMP5(vertices, strip);
        for (unsigned i = 0; i < length; ++i)
            indices[i] -= Skip;
        const std::uint32_t vertexOffset = start + Skip * Stride - batch;
        const std::uint32_t indexOffset = start - draw;
        std::memcpy(package.data() + batch + 4, &vertexOffset, sizeof(vertexOffset));
        std::memcpy(package.data() + draw + 36, &length, sizeof(length));
        std::memcpy(package.data() + draw + 40, &indexOffset, sizeof(indexOffset));
        return package.subspan(batch, start + end * Stride - batch);
    }
}
