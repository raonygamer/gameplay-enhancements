#include <gameplay/black/Gunfire.hpp>

#include <array>

/// @file
/// Each symbol's place in the USA release and the code that shows what it is.

namespace black
{
    /// @note Copies the position into the sound with movaps once it has a definition (0x13FC23 to 0x13FC33).
    constinit decltype(WeaponSound::Fire) WeaponSound::Fire = { "WeaponSound::fire", Stdcall, { 0x0013FC20, "55 8B EC 8B 48 58 83 E4 F0 85 C9 74 ? 8B 4D 08 0F 28 01 0F 29 40 10" } };
    /// @note Switches on the phase: below Started nothing, through Looping the loop's end, then the tail.
    constinit decltype(WeaponSound::Update) WeaponSound::Update = { "WeaponSound::update", Stdcall, { 0x0013FC90, "8B 48 5C 83 F9 03 0F 8C ? ? ? ? 83 F9 04 7E ?" } };
    /// @note Takes the hearing in EAX into ESI and the shooter's weapon's +0x108 from EDX at once (0x19FEA5).
    constinit decltype(Hearing::Hear) Hearing::Hear = { "Hearing::hear", Stdcall, { 0x0019FEA0, "83 EC 10 53 56 8B F0 8B 82 9C 02 00 00 8A 88 08 01 00 00" } };

    bool ResolveGunfire(const foundry::game::CodeSearch& code)
    {
        bool resolved = true;
        for (foundry::detail::ResolvedAddress* symbol : std::array<foundry::detail::ResolvedAddress*, 3>{ &WeaponSound::Fire, &WeaponSound::Update, &Hearing::Hear })
        {
            resolved = symbol->Resolve(code) && resolved;
        }
        return resolved;
    }
}
