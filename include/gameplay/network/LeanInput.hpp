#pragma once

#include <gameplay/LeanPose.hpp>

#include <foundry/network/Packet.hpp>

#include <chrono>
#include <cstdint>
#include <string_view>

namespace gameplay::network
{
    /// The only guest choice is which side to hold. The authority reconstructs the pose.
    struct LeanInput final : foundry::network::PacketOf<LeanInput>
    {
        static constexpr std::string_view Name = "gameplay:lean_input"; ///< Registered packet name.
        std::uint32_t Ticket = 0;                                       ///< Current loadout exchange on this connection.
        std::uint32_t Serial = 0;                                       ///< Increases for changes and heartbeats.
        std::int8_t Side = 0;                                           ///< Left, released or right.

        /// @return True for a named load, nonzero sequence and one legal button combination.
        bool IsValid() const noexcept
        {
            return Ticket && Serial && Side >= -1 && Side <= 1;
        }

        /// @param writer Outgoing packet body.
        /// @return True after writing all fields.
        bool WritePayload(Writer& writer) const override
        {
            return IsValid() && writer.Write(Ticket) && writer.Write(Serial) && writer.Write(Side);
        }

        /// @param reader Incoming packet body.
        /// @return Whether all fields passed validation.
        bool ReadPayload(Reader& reader) override
        {
            return reader.Read(Ticket) && reader.Read(Serial) && reader.Read(Side) && IsValid();
        }
    };

    /// Authority-side state, owned by one admitted connection for one load.
    class RemoteLean
    {
    public:
        using Clock = std::chrono::steady_clock;                        ///< Expiry advances even when a client stops sending.
        static constexpr auto Interval = std::chrono::milliseconds(50); ///< Refresh a held button at most 20 times per second.
        LeanPose Pose;                                                  ///< Cover and collision state derived by the server.

        /// @param command Validated input for this load.
        /// @param now Server receipt time.
        void Receive(const LeanInput& command, Clock::time_point now) noexcept
        {
            const auto advance = command.Serial - serial;
            if (serial && (!advance || advance >= 0x80000000u))
                return;
            serial = command.Serial;
            side = command.Side;
            expires = now + Interval * 4;
        }

        /// @param current Authoritative spawn or reposition generation.
        /// @param aiming Whether the server currently accepts sight input.
        /// @param now Server time.
        /// @return Signed input for the shared wall solver.
        std::int8_t Direction(std::uint32_t current, bool aiming, Clock::time_point now) noexcept
        {
            if ((placement && placement != current) || now >= expires)
            {
                Pose = {};
                side = 0;
            }
            placement = current;
            if (!aiming)
                side = 0;
            return side;
        }

    private:
        Clock::time_point expires{}; ///< Stale input cannot keep the player outside cover.
        std::uint32_t serial = 0;    ///< Last accepted sequence, including releases.
        std::uint32_t placement = 0; ///< Never carry an anchor across respawn or regroup.
        std::int8_t side = 0;        ///< Most recent accepted direction.
    };
}
