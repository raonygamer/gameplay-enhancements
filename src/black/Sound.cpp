#include <gameplay/black/Sound.hpp>

#include <array>

/// @file
/// Each symbol's place in the USA release and the code that shows what it is.

namespace black
{
    /// @note Copies the position into the sound with movaps once it has a definition (0x13FC23 to 0x13FC33).
    constinit decltype(WeaponSound::Fire) WeaponSound::Fire = { "WeaponSound::fire", Stdcall, { 0x0013FC20, "55 8B EC 8B 48 58 83 E4 F0 85 C9 74 ? 8B 4D 08 0F 28 01 0F 29 40 10" } };
    /// @note Switches on the phase: below Started nothing, through Looping the loop's end, then the tail.
    constinit decltype(WeaponSound::Update) WeaponSound::Update = { "WeaponSound::update", Stdcall, { 0x0013FC90, "8B 48 5C 83 F9 03 0F 8C ? ? ? ? 83 F9 04 7E ?" } };
    /// @note Refuses a request once the player's count reaches 0x40, then copies it in 0x50-byte steps.
    constinit decltype(ImpactSound::Queue) ImpactSound::Queue = { "ImpactSound::queue", Stdcall, { 0x0013FF80, "55 8B EC 83 E4 F0 83 EC 0C 8B 82 10 24 00 00 83 F8 40 56 73 ? 8B 31" } };
    /// @note Gathers which of the player's 0x80 slots are clear (+0x14E8, 0x1C-byte steps) before reading the queue.
    constinit decltype(ImpactSound::Play) ImpactSound::Play = { "ImpactSound::play", Stdcall, { 0x0014E790, "81 EC 90 00 00 00 53 33 DB 55 33 ED C6 44 24 0B 00 89 5C 24 0C 33 C0 8D 8E E8 14 00 00" } };
    /// @note Reads the position from the stack (0x1427A1), unlike Request, and keeps the rank at +0x1DE4.
    constinit decltype(ExplosionSound::Announce) ExplosionSound::Announce = {
        "ExplosionSound::announce", Stdcall, { 0x00142780, "55 8B EC 83 E4 F0 83 EC 20 83 F9 06 0F 84 ? ? ? ? A1 ? ? ? ? 8B 80 80 D3 00 00 0F 28 48 40 8B 45 08 0F 28 00" }
    };
    /// @note Reads the position from ESI (0x142851) and keeps the rank at +0x1DE0 and the position at +0x1DD0.
    constinit decltype(ExplosionSound::Request) ExplosionSound::Request = {
        "ExplosionSound::request", Stdcall, { 0x00142830, "55 8B EC 83 E4 F0 83 EC 20 83 F9 06 0F 84 ? ? ? ? A1 ? ? ? ? 8B 80 80 D3 00 00 0F 28 48 40 0F 28 06" }
    };
    /// @note Returns at once unless the frame asked for an explosion (+0x1E56), then checks the announcement (+0x1E57).
    constinit decltype(ExplosionSound::Start) ExplosionSound::Start = { "ExplosionSound::start", Stdcall, { 0x0014CF20, "55 8B 6C 24 08 8A 85 56 1E 00 00 84 C0 0F 84 ? ? ? ? 80 BD 57 1E 00 00 01" } };
    /// @note Finds a free part of 16 (+0x400, 0x30-byte steps) and adds the delay to the level's time (0x13E9AE).
    constinit decltype(ExplosionSound::Schedule) ExplosionSound::Schedule = {
        "ExplosionSound::schedule", Stdcall, { 0x0013E970, "55 8B EC 83 E4 F0 83 EC 0C A1 ? ? ? ? F3 0F 10 40 20 56 33 C0 8D 8A 00 04 00 00" }
    };
    /// @note Finds the EXPBASS sound by its key (0x14DF29) before filling a one-shot request.
    constinit decltype(ExplosionSound::Bass) ExplosionSound::Bass = {
        "ExplosionSound::bass", Stdcall, { 0x0014DF10, "55 8B EC 83 E4 F0 81 EC C8 00 00 00 0F 57 C0 56 57 8B 3D ? ? ? ? 6A 00 68 ? ? ? ? 8D 47 08 50" }
    };
    /// @note Returns at once for a loudness of zero or less (0x195454), then passes EBX, ESI and EDI to its helpers.
    constinit decltype(Hearing::Register) Hearing::Register = {
        "Hearing::register", Stdcall, { 0x00195450, "51 0F 57 C0 0F 2F 44 24 08 55 8B 6C 24 10 73 ? 8B 44 24 0C 55 50 53 8B D7 8B CE E8" }
    };

    bool ResolveSound(const foundry::game::CodeSearch& code)
    {
        bool resolved = true;
        for (foundry::detail::ResolvedAddress* symbol : std::array<foundry::detail::ResolvedAddress*, 10>{ &WeaponSound::Fire, &WeaponSound::Update, &ImpactSound::Queue,
                                                                                                           &ImpactSound::Play, &ExplosionSound::Announce, &ExplosionSound::Request, &ExplosionSound::Start, &ExplosionSound::Schedule, &ExplosionSound::Bass,
                                                                                                           &Hearing::Register })
        {
            resolved = symbol->Resolve(code) && resolved;
        }
        return resolved;
    }
}
