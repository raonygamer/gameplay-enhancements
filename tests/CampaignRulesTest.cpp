#include <gameplay/network/Loadout.hpp>
#include <gameplay/network/MovementInput.hpp>
#include <gameplay/network/SoldierLean.hpp>

#include <runner/tests/Suite.hpp>

#include <array>
#include <cstdint>
#include <span>

namespace
{
    using namespace gameplay::network;
    using foundry::network::Packet;
    using foundry::network::PacketView;

    /// @param packet Typed message to decode.
    /// @param bytes Entire packet, including bFoundry's name and revision.
    /// @return Whether the complete packet was accepted.
    bool Decode(Packet& packet, std::span<const std::uint8_t> bytes)
    {
        const auto view = PacketView::Parse(bytes);
        return view && packet.Read(*view);
    }

    /// @return Whether a sparse batch survives the wire and never binds to a recycled actor.
    bool Poses()
    {
        using namespace std::chrono_literals;
        constexpr auto Reach = gameplay::LeanPose::Reach;
        constexpr std::uint64_t Key = 0xAB00000001ull;
        constexpr black::Vector3 Centre{};
        constexpr auto Start = PacketView::HeaderSize;
        std::array<std::uint8_t, Start + 9 + 10 * LeanBatch::Limit> buffer{};
        auto stream = foundry::io::MemoryStream::Writable(buffer);
        Packet::Writer writer(stream);
        LeanBatch batch;
        batch.Ticket = 2;
        batch.Serial = 0xFFFFFFFFu;
        if (batch.Write(writer) || SoldierLean::Make(Key, { Reach, 0.f, Reach }).IsValid())
            return false;
        for (unsigned i = 0; i < batch.Limit; ++i)
            batch.Entries[batch.Count++] = SoldierLean::Make(Key + i, { 0.f, 0.f, -Reach });
        stream.Reset();
        LeanBatch copy;
        if (!batch.Write(writer) || stream.GetBytes().size() != buffer.size() || !Decode(copy, buffer) ||
            copy.Ticket != 2 || copy.Count != batch.Limit || copy.Entries.back().Character != Key + batch.Limit - 1 ||
            copy.Entries[0].Z != -127 || Decode(copy, stream.GetBytes().first(buffer.size() - 1)))
            return false;
        for (const auto count : { 0, 33, 255 })
        {
            buffer[Start + 8] = static_cast<std::uint8_t>(count);
            if (Decode(copy, buffer))
                return false;
        }
        buffer[Start + 8] = batch.Count;
        buffer.back() = 128;
        if (Decode(copy, buffer))
            return false;
        RemotePoseTable poses;
        const auto now = RemotePoseTable::Clock::now();
        poses.Receive(batch, now);
        if (poses.Step(39, Key, .1f, now) != Centre)
            return false;
        // The native index on this machine need not match the sender's.
        poses.Step(3, Key + 31, .1f, now);
        poses.Receive(batch, now);
        const auto half = poses.Step(39, Key, .0425f, now);
        if (!(half[2] < -.20f && half[2] > -.22f) || poses.Step(3, Key + 31, .1f, now)[2] > -.419f)
            return false;
        batch.Serial = 1;
        batch.Count = 1;
        batch.Entries[0] = SoldierLean::Make(Key, { Reach, 0.f, 0.f });
        poses.Receive(batch, now + 50ms);
        batch.Serial = 0xFFFFFFFFu;
        batch.Entries[0] = SoldierLean::Make(Key, Centre);
        poses.Receive(batch, now + 100ms);
        if (poses.Step(39, Key, 1.f, now + 199ms)[0] < .419f || poses.Step(3, Key + 31, .1f, now + 200ms) != Centre ||
            poses.Step(39, Key + 1, .1f, now + 201ms) != Centre)
            return false;
        poses.Reset();
        return poses.Step(39, Key, 1.f, now + 210ms) == Centre;
    }

    /// @return Zero when all fields are bounded and only valid combinations round-trip.
    int Run()
    {
        static_assert(LoadoutRequest::GetID() != LoadoutReply::GetID());
        static_assert(!Mission{ 2, 1 }.IsValid() && !Mission{ 9, 0 }.IsValid() && !Mission{ 1, 4 }.IsValid());
        static_assert(Mission{ 0, 0 }.IsValid() && Mission{ 8, 3 }.IsValid());
        static_assert(!Loadout{ { 0, 2 }, Finish::Insane }.IsValid());
        std::array<std::uint8_t, 32> buffer = {};
        auto stream = foundry::io::MemoryStream::Writable(buffer);
        Packet::Writer writer(stream);
        LoadoutRequest request;
        if (request.Write(writer))
            return 1;
        stream.Reset();
        request.Ticket = 120;
        LoadoutRequest copy;
        if (!request.Write(writer) || !Decode(copy, stream.GetBytes()) || copy.Ticket != request.Ticket)
            return 2;
        LoadoutReply reply;
        if (Decode(reply, stream.GetBytes()))
            return 3;
        buffer[PacketView::HeaderSize] = 0;
        if (Decode(copy, stream.GetBytes()))
            return 4;

        for (const auto finish : { Finish::Standard, Finish::Silver, Finish::Gold, Finish::Insane })
        {
            for (const bool bonus : { false, true })
            {
                for (const bool unlimited : { false, true })
                {
                    stream.Reset();
                    LoadoutReply sent;
                    sent.Ticket = 0x78563412;
                    sent.Rules = { { 5, 3 }, finish, bonus, unlimited };
                    if (!sent.Write(writer) || !Decode(reply, stream.GetBytes()) || reply.Ticket != sent.Ticket || reply.Rules != sent.Rules)
                        return 5;
                }
            }
        }
        const auto bytes = stream.GetBytes();
        if (bytes.size() != PacketView::HeaderSize + 9)
            return 6;
        for (std::size_t size = 0; size < bytes.size(); ++size)
            if (Decode(reply, bytes.first(size)))
                return 7;
        if (Decode(reply, std::span(buffer).first(bytes.size() + 1)))
            return 8;

        const auto rejects = [&](std::size_t offset, std::uint8_t value)
        {
            const auto saved = buffer[offset];
            buffer[offset] = value;
            const bool accepted = Decode(reply, bytes);
            buffer[offset] = saved;
            return !accepted;
        };
        constexpr auto Start = PacketView::HeaderSize + sizeof(std::uint32_t);
        if (!rejects(0, buffer[0] ^ 1) || !rejects(8, 2) || !rejects(Start, 2) || !rejects(Start, 255) ||
            !rejects(Start + 1, 0) || !rejects(Start + 1, 4) || !rejects(Start + 2, 4) || !rejects(Start + 3, 2) || !rejects(Start + 4, 255))
            return 9;
        MovementInput command;
        MovementInput decoded;
        command.Ticket = 2;
        command.Serial = 0xfffffffe;
        for (int side = -2; side <= 2; ++side)
        {
            stream.Reset();
            command.Side = static_cast<std::int8_t>(side);
            if (command.Write(writer) != (side >= -1 && side <= 1))
                return 10;
            if (command.IsValid())
            {
                const auto payload = stream.GetBytes();
                if (payload.size() != PacketView::HeaderSize + 10 || !Decode(decoded, payload) || decoded.Side != side ||
                    decoded.Ticket != 2 || decoded.Serial != command.Serial || Decode(decoded, payload.first(payload.size() - 1)))
                    return 11;
                buffer[payload.size() - 1] = 127;
                if (Decode(decoded, payload))
                    return 12;
            }
        }

        using namespace std::chrono_literals;
        RemoteMovement remote;
        const auto now = RemoteMovement::Clock::now();
        command.Side = 1;
        remote.Receive(command, now);
        if (remote.Direction(1, true, now + 30ms) != 1)
            return 13;
        command.Serial = 1;
        command.Side = -1;
        remote.Receive(command, now + 50ms);
        command.Side = 1;
        remote.Receive(command, now + 80ms);
        command.Serial = 0xffffffff;
        remote.Receive(command, now + 90ms);
        if (remote.Direction(1, true, now + 100ms) != -1 || remote.Direction(1, true, now + 250ms))
            return 14;
        command.Serial = 2;
        remote.Receive(command, now + 260ms);
        remote.Pose.Amount = 1.f;
        if (remote.Direction(2, true, now + 270ms) || remote.Pose.Amount != 0.f)
            return 15;
        command.Serial = 3;
        remote.Receive(command, now + 290ms);
        if (remote.Direction(2, false, now + 300ms) || remote.Direction(2, true, now + 310ms))
            return 16;
        command.Side = 0;
        command.Run = 1;
        command.Serial = 4;
        stream.Reset();
        if (!command.Write(writer) || !Decode(decoded, stream.GetBytes()) || decoded.Run != 1 || decoded.Side)
            return 17;
        remote.Receive(decoded, now + 320ms);
        if (!remote.Running(2, now + 519ms) || remote.Running(2, now + 520ms))
            return 18;
        command.Serial = 5;
        remote.Receive(command, now + 530ms);
        if (!remote.Running(2, now + 540ms) || remote.Running(3, now + 541ms) || remote.Running(3, now + 542ms))
            return 19;
        command.Serial = 6;
        command.Side = -1;
        if (command.IsValid())
            return 20;
        command.Side = 0;
        command.Run = 2;
        if (command.IsValid())
            return 21;
        remote.Receive(command, now + 550ms);
        if (remote.Running(3, now + 551ms))
            return 22;
        if (!Poses())
            return 23;
        return 0;
    }
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
