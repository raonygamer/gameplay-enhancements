#include <gameplay/SightMesh.hpp>

#include <foundry/black/Equipment.hpp>
#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace gameplay
{
    namespace
    {
        using Point = std::array<float, 3>;                        ///< Position in the world model.
        constexpr unsigned WorldStride = 24;                       ///< Position, packed normal and UV. No first-person bone weights.
        constexpr std::size_t MeshSize = 0x35F4;                   ///< Model header through the last near strip index.
        constexpr std::uint64_t Signature = 0x6E5D0680F1780AA9ULL; ///< Both retail editions use the same mesh.

        /// @param data Unrelocated geometry dictionary from a stage bundle.
        /// @return SPAS world mesh, without crossing the dictionary boundary.
        std::span<std::byte> FindSPAS(std::span<std::byte> data) noexcept
        {
            black::ModelDictionary table;
            if (data.size() < sizeof(table))
                return {};
            std::memcpy(&table, data.data(), sizeof(table));
            const std::size_t first = table.Entries.GetAddress();
            if (first > data.size() || table.Count > (data.size() - first) / sizeof(black::ModelEntry))
                return {};
            for (std::size_t i = 0; i < table.Count; ++i)
            {
                black::ModelEntry item;
                std::memcpy(&item, data.data() + first + i * sizeof(item), sizeof(item));
                if (item.ID() != *black::ResourceKey::Encode("BG1_SHG_LOD"))
                    continue;
                const std::size_t start = item.Object.GetAddress();
                if (start < first + table.Count * sizeof(item) || start > data.size() || data.size() - start < MeshSize)
                    return {};
                return data.subspan(start, MeshSize);
            }
            return {};
        }
    }

    std::span<std::byte> SightMesh::OpenWorld(std::span<std::byte> geometry) noexcept
    {
        auto model = FindSPAS(geometry);
        if (model.empty() || Fingerprint(model) != Signature)
            return {};

        // The far draw has two flat side plates. The near draw models both
        // sides of each support. Neither shares the skinned model's origin.
        constexpr float PinY = .0075f, PinZ = -.004f;
        constexpr float PlateY = .06075f, PlateZ = .19843f;
        constexpr float PlateHalfHeight = .01218f;
        const auto unfold = [&](unsigned start, unsigned first, unsigned end, bool plate)
        {
            for (auto i = first; i < end; ++i)
            {
                auto* vertex = model.data() + start + i * WorldStride;
                Point point;
                std::memcpy(point.data(), vertex, sizeof(point));
                const auto y = point[1], z = point[2];
                if (plate)
                {
                    // The front edge of the butt meets the end of the arms.
                    point[1] = 2.f * PinY - PlateY + .0103f - (z - PlateZ);
                    point[2] = 2.f * PinZ - PlateZ - PlateHalfHeight + (y - PlateY);
                }
                else
                {
                    point[1] = 2.f * PinY - y;
                    point[2] = 2.f * PinZ - z;
                }
                std::memcpy(vertex, point.data(), sizeof(point));
                RotateStockNormal(vertex + sizeof(point), plate);
            }
        };
        constexpr unsigned Far = 0x190, Near = 0xB30;
        unfold(Far, 37, 49, true);
        unfold(Far, 49, 61, false);
        unfold(Near, 173, 197, true);
        unfold(Near, 230, 262, false);
        unfold(Near, 374, 406, false);

        // Keep the original centre used for placement and LOD selection.
        // Culling uses both the shared sphere and the individual draw boxes.
        Point centre;
        float radius;
        std::memcpy(centre.data(), model.data(), sizeof(centre));
        std::memcpy(&radius, model.data() + sizeof(centre), sizeof(radius));
        float squared = radius * radius;
        const auto bounds = [&](unsigned draw, unsigned start, unsigned count)
        {
            Point low, high;
            low.fill(std::numeric_limits<float>::max());
            high.fill(std::numeric_limits<float>::lowest());
            for (unsigned i = 0; i < count; ++i)
            {
                Point vertex;
                std::memcpy(vertex.data(), model.data() + start + i * WorldStride, sizeof(vertex));
                float distance = 0.f;
                for (unsigned axis = 0; axis < 3; ++axis)
                {
                    low[axis] = std::min(low[axis], vertex[axis]);
                    high[axis] = std::max(high[axis], vertex[axis]);
                    const auto delta = centre[axis] - vertex[axis];
                    distance += delta * delta;
                }
                squared = std::max(squared, distance);
            }
            std::memcpy(model.data() + draw, high.data(), sizeof(high));
            std::memcpy(model.data() + draw + 16, low.data(), sizeof(low));
        };
        bounds(0x130, Far, 91);
        bounds(0x160, Near, 406);
        radius = std::sqrt(squared) + .0001f;
        std::memcpy(model.data() + sizeof(centre), &radius, sizeof(radius));
        return model.first(Near + 406 * WorldStride);
    }
}
