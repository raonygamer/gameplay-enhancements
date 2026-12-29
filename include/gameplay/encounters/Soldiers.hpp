#pragma once

#include <foundry/black/CharacterModels.hpp>

#include <array>

namespace gameplay::encounters
{
    /// Extends a resident unit's roster with shield and shock soldiers from the same retail game.
    struct Soldiers
    {
        /// @param source Retail level's relocated model package.
        /// @param unit Unit entering the scene, before the pool resolves its bodies.
        /// @return Whether every required class was bound.
        bool Install(const black::CharacterModels& source, black::CharacterModels& unit);

        /// Space for one merged dictionary in title memory. The two retail packages have at most twelve models together.
        struct Catalog
        {
            std::array<black::ModelEntry, 16> Entries; ///< Unit entries first, then missing entries from the second package.
        };

        std::array<Catalog, 5> Catalogs; ///< Models, types, animation sets, clips and skeletons.
    };
}
