#include <gameplay/RankStar.hpp>

#include <foundry/ui/scene/NodeTree.hpp>
#include <foundry/ui/scene/Painter.hpp>

#include <array>
#include <cmath>
#include <numbers>

namespace gameplay
{
    namespace
    {
        using namespace foundry::ui::scene;

        /// A five-pointed star's points: tips at even indices, the inner corners between them.
        constexpr std::size_t PointCount = 10;
        /// Inner corners' radius over the tips': where the lines between alternate tips cross.
        constexpr float InnerRatio = 0.381966f;
    }

    void RankStars::Draw(Painter& painter, Point size) const
    {
        const float outer = Size * 0.5f;
        const float centreY = size.Y * 0.5f;
        for (std::uint32_t star = 0; star < Count; ++star)
        {
            const Point centre = { Lead + outer + static_cast<float>(star) * (Size + Gap), centreY };
            std::array<Point, PointCount> points;
            for (std::size_t index = 0; index < PointCount; ++index)
            {
                // From the top tip, clockwise down the screen.
                const float angle = -std::numbers::pi_v<float> * 0.5f + static_cast<float>(index) * std::numbers::pi_v<float> / 5.f;
                const float radius = index % 2 == 0 ? outer : outer * InnerRatio;
                points[index] = { centre.X + radius * std::cos(angle), centre.Y + radius * std::sin(angle) };
            }
            for (std::size_t index = 0; index < PointCount; ++index)
            {
                painter.Triangle(centre, points[index], points[(index + 1) % PointCount], Tint);
            }
        }
    }

    NodeID RankStarBlueprint::Construct(NodeTree& tree, NodeID parent) const
    {
        const NodeID node = tree.Create(parent, "rank-stars");
        tree.Add<RankStars>(node, RankStars{ .Count = count });
        return node;
    }
}
