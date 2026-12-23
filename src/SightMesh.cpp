#include <gameplay/SightMesh.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace gameplay
{
    namespace
    {
        /// Original vertices used by a sight refinement.
        struct Region
        {
            unsigned First;     ///< Index of the first vertex.
            unsigned End;       ///< First vertex after the region.
            std::uint64_t Hash; ///< Signature before the model is relocated.
        };

        /// A retail first-person draw before BLACK relocates the package.
        struct Layout
        {
            std::size_t Size;      ///< Complete file size in bytes.
            std::uint64_t Key;     ///< First-person resource ID.
            unsigned Batch;        ///< Weapon vertex batch header.
            unsigned Draw;         ///< Indexed triangle strip header.
            unsigned Start;        ///< Vertex data offset.
            std::uint64_t Header;  ///< Original batch and draw signature.
            unsigned Strip;        ///< Offset of the original strip from the vertices.
            std::uint64_t Indices; ///< Signature of the original strip.
            Region Rear;           ///< Drum or leaf.
            Region Front;          ///< Post or hood, empty for an unchanged post.
        };

        /// USA and EU models, including both finishes of each weapon.
        constexpr Layout Models[] = {
            { 0xD201C, *black::ResourceKey::Encode("BG1_MP1"), 0x23110, 0x23150, 0x231B0, 0x20C28B3115C5B7AFULL, 0x36810, 0x4CEA3C3019898B91ULL, { 4416, 4554, 0x88507257CEEA95E4ULL }, {} },
            { 0xC301C, *black::ResourceKey::Encode("BG1_MP5"), 0x1312C, 0x13180, 0x4B0B0, 0xDDDAD805AEADBD64ULL, 0x36810, 0x4CEA3C3019898B91ULL, { 4416, 4554, 0x88507257CEEA95E4ULL }, {} },
            { 0xC17F7, *black::ResourceKey::Encode("BG1_AK1"), 0x23B2C, 0x23B80, 0x55090, 0xBE54BADCE9369A5CULL, 0x2FE00, 0xFE939146628C780CULL, { 3613, 3655, 0x5E6EC660858B5DD6ULL }, { 3035, 3049, 0xEAE134E7A44BD8FBULL } },
            { 0xB17F7, *black::ResourceKey::Encode("BG1_AK5"), 0x13B2C, 0x13B80, 0x45090, 0x530F4FC8A4356F5EULL, 0x2FE00, 0xFE939146628C780CULL, { 3613, 3655, 0xA8A8B256D64E0130ULL }, { 3035, 3049, 0x3EC0B4B246AFD5F5ULL } },
            { 0xD0EA0, *black::ResourceKey::Encode("BG1_ASR"), 0x23D30, 0x23D70, 0x23DD0, 0x54DFA6492FB68495ULL, 0x35730, 0xD7C65EAFE21A3D5FULL, { 3957, 4040, 0x272CB5E137E1E864ULL }, { 4513, 4567, 0x3970D72655EA8168ULL } },
            { 0xBF5AF, *black::ResourceKey::Encode("BG1_AS5"), 0x13D4C, 0x13DA0, 0x4ABD0, 0x1F624A71F2A0165BULL, 0x35730, 0xD7C65EAFE21A3D5FULL, { 3957, 4040, 0x272CB5E137E1E864ULL }, { 4513, 4567, 0x3970D72655EA8168ULL } },
            { 0xA48BF, *black::ResourceKey::Encode("BG1_SHG"), 0x11730, 0x11770, 0x117D0, 0xB34E6469D3D3DCB1ULL, 0x2BB30, 0x61B006D5BD31B837ULL, { 987, 2458, 0xAF2879156C70B70CULL }, {} },
            { 0xA48BF, *black::ResourceKey::Encode("BG1_SH5"), 0x11730, 0x11770, 0x117D0, 0x68A6CFC0939DF896ULL, 0x2BB60, 0x82CE591529491F89ULL, { 2683, 2930, 0x00373F856B7E7ED3ULL }, { 3749, 4973, 0xDE9109D900312827ULL } },
            { 0xA539B, *black::ResourceKey::Encode("BG1_P90"), 0x226CC, 0x22720, 0x4AE30, 0x9C9DBD8ABD94CD70ULL, 0x27000, 0xA0160976128E26F0ULL, { 3336, 3838, 0x5C9FEF444DD954B9ULL }, {} },
            { 0x9539B, *black::ResourceKey::Encode("BG1_P95"), 0x126B0, 0x126F0, 0x12750, 0x9BD4619D0302B644ULL, 0x27000, 0xA0160976128E26F0ULL, { 3336, 3838, 0x5C9FEF444DD954B9ULL }, {} },
            { 0xC8099, *black::ResourceKey::Encode("BG1_M16"), 0x23E30, 0x23E70, 0x23ED0, 0x3C4915D0D4ABF5E7ULL, 0x2F230, 0xCD32F36F904103DCULL, { 2920, 2970, 0x62ACF2CB231026F2ULL }, {} },
            { 0xB8099, *black::ResourceKey::Encode("BG1_M45"), 0x13E30, 0x13E70, 0x13ED0, 0x3C4915D0D4ABF5E7ULL, 0x2F230, 0xCD32F36F904103DCULL, { 2920, 2970, 0x62ACF2CB231026F2ULL }, {} },
            { 0xD7013, *black::ResourceKey::Encode("BG1_BNS"), 0x27F4C, 0x27FA0, 0x604C0, 0xD55DB10F0255DC2EULL, 0x36E10, 0x9CC48B64617D4F43ULL, { 2457, 2507, 0x227016630CD04BC0ULL }, {} }
        };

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

    bool SightMesh::IsP90(std::uint64_t model) noexcept
    {
        return model == *black::ResourceKey::Encode("BG1_P90") || model == *black::ResourceKey::Encode("BG1_P95");
    }

    bool SightMesh::MatchesSize(std::size_t size) noexcept
    {
        return std::ranges::any_of(Models, [size](const Layout& model)
        {
            return model.Size == size;
        });
    }

    std::span<std::byte> SightMesh::Open(std::span<std::byte> package) noexcept
    {
        if (package.size() < 24 || reinterpret_cast<std::uintptr_t>(package.data()) % alignof(std::uint16_t))
            return {};
        std::uint64_t key;
        std::memcpy(&key, package.data() + 16, sizeof(key));
        const auto model = std::ranges::find_if(Models, [&](const Layout& entry)
        {
            return entry.Size == package.size() && entry.Key == key;
        });
        if (model == std::end(Models))
            return {};
        const auto batch = model->Batch, draw = model->Draw, start = model->Start;
        if (Fingerprint(package.subspan(batch, draw + 48 - batch)) != model->Header)
            return {};

        // The verified draw header fixes the original count for this model.
        std::uint16_t count;
        std::memcpy(&count, package.data() + draw + 36, sizeof(count));
        if (count > Skip * Stride / 2 || count * 2u > package.size() - start - model->Strip)
            return {};
        const auto original = package.subspan(start + model->Strip, count * 2);
        const auto matches = [&](const Region& range)
        {
            return !range.End || Fingerprint(package.subspan(start + range.First * Stride, (range.End - range.First) * Stride)) == range.Hash;
        };
        if (Fingerprint(original) != model->Indices || !matches(model->Rear) || !matches(model->Front))
            return {};

        auto* vertices = package.data() + start;
        if (count != MP5Count && count != AKCount && count != G36CCount && count != SPASCount && count != P90Count && count != M16Count && count != BonusCount)
            return {};
        // The weapon and arms have separate copies of the combined vertices.
        // Keep the longer strip and new vertices in this draw's unused arm
        // slots. The SPAS and bonus rifle put the arms partway through the vertex buffer.
        const bool silver = key == *black::ResourceKey::Encode("BG1_SH5");
        unsigned free = 0;
        if (count == SPASCount)
            free = silver ? 84 : 3423;
        else if (count == BonusCount)
            free = 4648;
        const unsigned skip = free ? 0 : Skip;
        auto* indices = reinterpret_cast<std::uint16_t*>(vertices + free * Stride);
        std::memcpy(indices, original.data(), original.size());
        const std::span strip(indices, Skip * Stride / sizeof(std::uint16_t));
        std::uint16_t length;
        switch (count)
        {
        case MP5Count:
            length = RoundMP5(vertices, strip);
            break;
        case AKCount:
            length = ShapeAK47(vertices, strip);
            break;
        case M16Count:
        case BonusCount:
            length = RoundM16(vertices, strip, free + Skip, count == BonusCount);
            break;
        case P90Count:
            length = MountP90(vertices, strip);
            break;
        case SPASCount:
            length = UnfoldSPAS(vertices, strip, free + Skip, silver);
            break;
        case G36CCount:
            length = ShapeG36C(vertices, strip);
            break;
        default:
            return {};
        }
        if (skip)
            for (unsigned i = 0; i < length; ++i)
                indices[i] -= skip;
        const std::uint32_t vertexOffset = start + skip * Stride - batch;
        const std::uint32_t indexOffset = start + free * Stride - draw;
        std::memcpy(package.data() + batch + 4, &vertexOffset, sizeof(vertexOffset));
        std::memcpy(package.data() + draw + 36, &length, sizeof(length));
        std::memcpy(package.data() + draw + 40, &indexOffset, sizeof(indexOffset));
        return package.subspan(batch, start + std::max({ model->Front.End, model->Rear.End, free + First }) * Stride - batch);
    }
}
