#pragma once

#include <foundry/network/Packet.hpp>

#include <cstdint>
#include <string_view>

/// Gameplay+ packets exchanged over an existing campaign service.
namespace gameplay::network
{
    /// The host chooses the weapon table once per mission, independently of streaming units.
    enum class Finish : std::uint8_t
    {
        Standard, ///< Retail weapons.
        Silver,   ///< Retail silver resources.
        Gold,     ///< Earned gold replacements for the player.
        Insane,   ///< Gold bonuses for all weapons and the extra inventory slot.
    };

    /// Identifies the native mission. A new request distinguishes retries of the same level.
    struct Mission
    {
        std::uint8_t Level = 0;      ///< Disc level ID.
        std::uint8_t Difficulty = 0; ///< Native difficulty, including Black Ops for INSANE.

        /// @return Whether both releases of BLACK have this level and difficulty.
        constexpr bool IsValid() const noexcept
        {
            return Level <= 8 && Level != 2 && Difficulty <= 3;
        }

        /// @return Whether both fields agree.
        constexpr bool operator==(const Mission&) const noexcept = default;
    };

    /// Only the host publishes these decisions. No client preferences cross the wire.
    struct Loadout
    {
        Mission Destination;               ///< Where BLACK should apply the rule.
        Finish Weapons = Finish::Standard; ///< Weapon resource and upgrade selection.
        bool Bonus = false;                ///< M16A2 actually selected by the loader.
        bool Unlimited = false;            ///< Campaign reserve default, before an explicit server override.

        /// @return Whether this combination can be selected in the game.
        constexpr bool IsValid() const noexcept
        {
            return Destination.IsValid() && Weapons <= Finish::Insane && (Weapons != Finish::Insane || Destination.Difficulty == 3);
        }

        /// @param other Proposed reserve update for these weapons.
        /// @return Whether the immutable decisions match, including the native starting weapon.
        constexpr bool SameWeapons(const Loadout& other) const noexcept
        {
            return Destination == other.Destination && Weapons == other.Weapons && Bonus == other.Bonus;
        }

        /// @return Whether no update is needed.
        constexpr bool operator==(const Loadout&) const noexcept = default;
    };

    /// Requests the current policy. The counter has no authority over mission selection or identity.
    struct LoadoutRequest final : foundry::network::PacketOf<LoadoutRequest>
    {
        static constexpr std::string_view Name = "gameplay:request_loadout"; ///< Gameplay+ wire name.
        std::uint32_t Ticket = 0;                                            ///< Nonzero counter local to the requesting player.

        /// @param writer Outgoing packet body.
        /// @return Whether a nonzero ticket was written.
        bool WritePayload(Writer& writer) const override
        {
            return Ticket && writer.Write(Ticket);
        }

        /// @param reader Incoming packet body.
        /// @return Whether a nonzero ticket was read.
        bool ReadPayload(Reader& reader) override
        {
            return reader.Read(Ticket) && Ticket;
        }
    };

    /// The reply also carries reserve changes until the next mission request.
    struct LoadoutReply final : foundry::network::PacketOf<LoadoutReply>
    {
        static constexpr std::string_view Name = "gameplay:loadout"; ///< Gameplay+ wire name.
        std::uint32_t Ticket = 0;                                    ///< Echo of the current request on this connection.
        Loadout Rules;                                               ///< Validated mission decisions.

        /// @param writer Outgoing packet body.
        /// @return Whether a ticket and valid campaign decisions were written.
        bool WritePayload(Writer& writer) const override
        {
            return Ticket && Rules.IsValid() && writer.Write(Ticket) && writer.Write(Rules.Destination.Level) &&
                   writer.Write(Rules.Destination.Difficulty) && writer.Write(Rules.Weapons) && writer.Write(Rules.Bonus) && writer.Write(Rules.Unlimited);
        }

        /// @param reader Incoming packet body.
        /// @return Whether all fields and their combination are valid.
        bool ReadPayload(Reader& reader) override
        {
            return reader.Read(Ticket) && Ticket && reader.Read(Rules.Destination.Level) && reader.Read(Rules.Destination.Difficulty) &&
                   reader.Read(Rules.Weapons) && reader.Read(Rules.Bonus) && reader.Read(Rules.Unlimited) && Rules.IsValid();
        }
    };
}
