#pragma once

#include <foundry/black/ResourceKey.hpp>
#include <foundry/black/UnitFile.hpp>

#include <array>
#include <cstdint>

/// Changes to individual INSANE encounters.
namespace gameplay::encounters
{
    /// Additional arrivals at the museum, attached to the same relay as the door explosions.
    /// The title owns the arrival queues, orders and characters. This storage lives as long as their definitions.
    struct alignas(16) Museum
    {
        using Key = std::array<std::uint32_t, 2>; ///< Script object identity, low word first.

        /// One additional arrival, relative to a named entrance in the original attack.
        struct Arrival
        {
            Key ID;                 ///< Stable across restarts and different machines.
            std::uint32_t Entrance; ///< Low word of the entrance to inherit an order from.
            std::uint32_t Kind;     ///< Native spawn class in the stage dispatch table.
            std::uint64_t Weapon;   ///< Name of the gun to equip at character creation.
            float X;                ///< Offset across the room.
            float Z;                ///< Offset along the room.
            float Delay;            ///< Seconds after the explosion.
        };

        static constexpr std::uint32_t District = 0x72AE2D2C;                         ///< Veblensk's gameplay scripts.
        static constexpr Key Breach = { 0x5039D804, District };                       ///< Timer armed by the museum approach.
        static constexpr Key Window = { 0x5039BF05, District };                       ///< Upper window across from the starting building.
        static constexpr auto Rifle = *black::ResourceKey::Encode("BG1_SNR");         ///< WA2000.
        static constexpr auto Revolver = *black::ResourceKey::Encode("BG1_MGN");      ///< Magnum.
        static constexpr auto Shotgun = *black::ResourceKey::Encode("BG1_SHG");       ///< SPAS-12.
        static constexpr auto MachinePistol = *black::ResourceKey::Encode("BG1_SM3"); ///< MAC-10.
        static constexpr std::array<Arrival, 4> Wave = { {
            { { 0x503A0001, District }, 0x5039BF54, 9, Revolver, -1.25f, -0.35f, 0.15f },
            { { 0x503A0002, District }, 0x5039CABE, 5, Shotgun, -0.35f, -1.35f, 0.45f },
            { { 0x503A0003, District }, 0x5039BF53, 7, MachinePistol, -1.55f, -0.8f, 1.0f },
            { { 0x503A0004, District }, 0x5039CABE, 7, MachinePistol, -1.4f, -2.35f, 1.65f },
        } }; ///< Elite, shock trooper and two riot shields in separate lanes.

        /// @param key Identity taken from the original character definition.
        /// @return Replacement weapon, or zero to keep the title's choice.
        static constexpr std::uint64_t Armament(Key key) noexcept
        {
            if (key == Window)
                return Rifle;
            for (const auto& arrival : Wave)
                if (key == arrival.ID)
                    return arrival.Weapon;
            return 0;
        }

        /// @param weapon Gun still attached when BLACK clears the dying soldier's script key.
        /// @param point Current position, including movement during the fall.
        /// @return Whether this drop is inside the inaccessible upper window recess.
        static constexpr bool AtWindow(std::uint64_t weapon, const std::array<float, 4>& point) noexcept
        {
            return weapon == Rifle && point[0] >= -22.5f && point[0] <= -20.f &&
                   point[1] >= 1.f && point[1] <= 3.f && point[2] >= 29.75f && point[2] <= 32.75f;
        }

        /// @param script Relocated stage before BLACK sizes its tables.
        /// @return Whether all four entrances and the timer were installed together.
        bool Install(black::StageScript& script);

        static constexpr std::size_t Records = 1024;                  ///< Upper bound for the two retail stage tables.
        static constexpr std::size_t Targets = 7;                     ///< Two blasts, the follow-up timer, three arrivals and the last effect.
        std::array<black::ScriptRecord, Records + Wave.size()> Table; ///< Original records, then the additional points.
        std::array<black::SpawnRecord, Wave.size()> Points;           ///< Aligned placements and initial orders.
        black::TimerRecord Timer;                                     ///< Original timing with four additional targets.
        std::array<Key, Targets + Wave.size()> Links;                 ///< Original targets keep their order.
    };

    static_assert(offsetof(Museum, Points) % 16 == 0);
}
