#pragma once

#include <foundry/black/CharacterModels.hpp>

#include <array>
#include <cstdint>

/// Resources used by the museum encounter.
namespace gameplay::encounters
{
    /// Extends a resident unit's roster with shield and shock soldiers from the same retail game.
    struct Soldiers
    {
        /// @param source Retail level's relocated model package.
        /// @param unit Unit entering the scene, before the pool resolves its bodies.
        /// @return Whether the combined dictionaries fit and every required class was found.
        bool Prepare(const black::CharacterModels& source, const black::CharacterModels& unit);

        /// Publish all five dictionaries only after the corresponding script edit succeeds.
        ///
        /// @param unit Same unit passed to a successful Prepare in this callback.
        void Bind(black::CharacterModels& unit);

        /// Space for one merged dictionary in title memory. The two retail packages have at most twelve models together.
        struct alignas(16) Catalog
        {
            std::array<black::ModelEntry, 16> Entries; ///< Unit entries first, then missing entries from the second package.
            std::uint32_t Count;                       ///< Entries prepared for publication.
        };

        std::array<Catalog, 5> Catalogs; ///< Models, types, animation sets, clips and skeletons.
    };
}
