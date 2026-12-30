#pragma once

#include <gameplay/Export.hpp>

#include <foundry/script/UnitScript.hpp>

#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

/// Optional additions to BLACK's campaign scripts.
namespace gameplay::encounters
{
    /// One optional defender, with an independent hold and a single existing source of activation.
    struct Post
    {
        static constexpr std::uint32_t SpawnDomain = 0x47502B53; ///< High word reserved here for Gameplay+ arrivals.
        static constexpr std::uint32_t OrderDomain = 0x47502B48; ///< High word for their holds.

        std::uint8_t Level;             ///< Disc level, independent of menu order.
        std::uint8_t Unit;              ///< One-based unit number.
        std::uint8_t Number;            ///< Stable local ID, independent of table position.
        black::ScriptKey Area;          ///< One-shot volume on the approach.
        black::ScriptKey Output;        ///< Existing edge identifying the intended fight.
        black::ScriptKey Source;        ///< Native infantry template in this unit.
        std::uint8_t Class;             ///< Expected class of that template.
        std::uint64_t Weapon;           ///< Name in BLACK's weapon database.
        std::array<float, 4> Placement; ///< Grounded position and bearing toward the first clear firing lane.
        float Radius;                   ///< Metres the hold permits the soldier to move.

        /// @return Stable identity for the arrival, including its level and unit for replication.
        constexpr black::ScriptKey GetKey() const noexcept
        {
            return { std::uint32_t(Level) << 16 | std::uint32_t(Unit) << 8 | Number, SpawnDomain };
        }

        /// @return Separate key for the post's hold, never a mission order.
        constexpr black::ScriptKey GetOrder() const noexcept
        {
            return { GetKey()[0], OrderDomain };
        }
    };

    /// Immutable INSANE additions selected against each unit's original script and scenery.
    struct GAMEPLAY_API EncounterPlan
    {
        static constexpr unsigned LevelCount = 9; ///< Disc levels 0 through 8, with level 2 unused.
        static constexpr unsigned UnitCount = 7;  ///< Largest unit number in a USA mission.
        static constexpr unsigned Limit = 4;      ///< Maximum distinct posts in any one unit.

        /// @param level Disc level number.
        /// @param unit One-based unit number.
        /// @return All posts in this unit, empty for transitions and unrecognized locations.
        static std::span<const Post> GetPosts(std::uint8_t level, int unit) noexcept;

        /// @param key Full identity of an attempted arrival.
        /// @return Static plan for that arrival, or null for a hold or unrelated object.
        static const Post* Find(black::ScriptKey key) noexcept;

        /// Adds the unit's posts as one edit, after their models and guns have been checked.
        ///
        /// @param script Editor shared with other subscribers.
        /// @param posts Selected defenders for this unit.
        /// @return Success or the reason none were added.
        /// @note USA 0x189160 uses Enabled and Delay separately. As in the retail area-triggered
        ///       records, delay is zero and Enabled starts clear. Each activation has one arrival.
        ///       Of 936 USA holds, 755 pair NoAnimations with 2 at +0x45. Use this ordinary pair.
        static std::expected<void, std::string_view> Install(foundry::script::UnitScript& script, std::span<const Post> posts);
    };
}
