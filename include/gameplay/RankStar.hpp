#pragma once

#include <gameplay/Export.hpp>

#include <foundry/ui/scene/Geometry.hpp>
#include <foundry/ui/scene/NodeBlueprint.hpp>
#include <foundry/ui/screens/MovieStage.hpp>

#include <cstdint>

namespace foundry::ui::scene
{
    class NodeTree;
    class Painter;
}

namespace gameplay
{
    /// Draws a rank's five-pointed stars in a row, from the slot's left edge after a lead, centred down it.
    struct GAMEPLAY_API RankStars
    {
        static constexpr float Size = 11.f; ///< Each star's outer diameter, about the capitals' height of a menu row.
        static constexpr float Gap = 2.f;   ///< Space between two stars.
        static constexpr float Lead = 5.f;  ///< Space before the first star, after the value.

        std::uint32_t Count = 0;                                        ///< Stars to draw.
        foundry::ui::scene::Colour Tint = foundry::ui::screens::Shaded; ///< The value's own white.

        /// Room the stars take, the lead included.
        ///
        /// @param count Stars drawn.
        /// @return Width in stage units.
        static constexpr float Width(std::uint32_t count) noexcept
        {
            return count ? Lead + static_cast<float>(count) * Size + static_cast<float>(count - 1) * Gap : 0.f;
        }

        /// Fills each star with ten triangles around its centre.
        ///
        /// @param painter Recorder in the node's local coordinates.
        /// @param size Width and height of the arranged slot.
        void Draw(foundry::ui::scene::Painter& painter, foundry::ui::scene::Point size) const;
    };

    /// A node drawing a rank's stars, for the operator profile's rank row.
    class GAMEPLAY_API RankStarBlueprint final : public foundry::ui::scene::NodeBlueprint
    {
    public:
        /// @param stars Stars to draw.
        explicit RankStarBlueprint(std::uint32_t stars) noexcept :
            count(stars)
        {
        }

        /// Adds a node filling its parent with RankStars.
        ///
        /// @param tree Tree that owns the result.
        /// @param parent Existing parent in that tree.
        /// @return The node.
        foundry::ui::scene::NodeID Construct(foundry::ui::scene::NodeTree& tree, foundry::ui::scene::NodeID parent) const override;

    private:
        std::uint32_t count; ///< Stars to draw.
    };
}
