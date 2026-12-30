#pragma once

#include <gameplay/Export.hpp>
#include <gameplay/LeanPose.hpp>

#include <foundry/network/Packet.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <string_view>
#include <vector>

namespace gameplay::network
{
    /// An offset from the unmodified animated head, independent of body rotation at the receiver.
    struct GAMEPLAY_API SoldierLean
    {
        std::uint64_t Character = 0; ///< Native script identity, never a pointer or pool index.
        std::int8_t X = 0;           ///< Signed world X in 1/127ths of the reachable distance.
        std::int8_t Z = 0;           ///< Signed world Z in the same units.

        /// @param character Spawn identity assigned by the simulation.
        /// @param offset Horizontal eye movement in world coordinates.
        /// @return Quantized sample, or an empty identity for a malformed pose.
        static SoldierLean Make(std::uint64_t character, const black::Vector3& offset) noexcept;

        /// @return Whether the two components describe a physically reachable pose.
        bool IsValid() const noexcept;
    };

    /// Sparse, self-contained updates. More than one packet may be sent in a single step.
    struct GAMEPLAY_API LeanBatch final : foundry::network::PacketOf<LeanBatch>
    {
        static constexpr std::string_view Name = "gameplay:soldier_lean"; ///< Registered message name.
        static constexpr std::size_t Limit = 32;                          ///< At most 329 body bytes per datagram.
        std::uint32_t Ticket = 0;                                         ///< Receiver's own load admission.
        std::uint32_t Serial = 0;                                         ///< Nonzero sequence for the current authority.
        std::uint8_t Count = 0;                                           ///< Number of valid offsets in Entries.
        std::array<SoldierLean, Limit> Entries{};                         ///< Only actors moving or holding a lean.

        /// @param writer Outgoing packet body.
        /// @return Whether all samples were valid and written.
        bool WritePayload(Writer& writer) const override;

        /// @param reader Incoming packet body.
        /// @return Whether all samples were present and valid.
        bool ReadPayload(Reader& reader) override;
    };

    /// One receive slot per local brain. Unknown network keys cannot allocate slots.
    class GAMEPLAY_API RemotePoseTable
    {
    public:
        using Clock = std::chrono::steady_clock;                        ///< Receiver time, independent of a stalled sender.
        static constexpr auto Interval = std::chrono::milliseconds(50); ///< Maximum interval between fresh pose samples.

        /// @param slot Local brain index, independent of the sender's assignments.
        /// @param character Identity occupying that local slot, zero on release.
        /// @param delta Simulation step, in seconds.
        /// @param now Receiver time for stale-sample rejection.
        /// @return Smoothed world offset for drawing only.
        black::Vector3 Step(std::size_t slot, std::uint64_t character, float delta, Clock::time_point now);

        /// @param batch Validated batch from the admitted authority.
        /// @param now Local receipt time.
        void Receive(const LeanBatch& batch, Clock::time_point now) noexcept;

        /// Revoke all assignments and serials at the end of this load or connection.
        void Reset() noexcept;

    private:
        /// Interpolate only successive samples of the same occupant.
        struct Track
        {
            SoldierLean Last;            ///< Last target in world axes.
            std::uint32_t Serial = 0;    ///< Newest accepted packet for this actor.
            Clock::time_point Expires{}; ///< Deadline to start returning to the native stance.
            black::Vector3 Display{};    ///< Current visual offset.
        };

        std::vector<Track> slots; ///< Grows only to cover actual local assignments.
    };
}
