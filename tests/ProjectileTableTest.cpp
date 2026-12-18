#include <gameplay/ProjectileTable.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <cstdio>
#include <string_view>

namespace
{
    int failures = 0;

    /// @param passed Whether the check held.
    /// @param what What was checked.
    void Check(bool passed, const char* what)
    {
        if (!passed)
        {
            std::fprintf(stderr, "FAIL: %s\n", what);
            ++failures;
        }
    }

    /// @param table A table.
    /// @param weapon A weapon's name in the game.
    /// @return The speed the table gives it, or a negative number for none.
    float SpeedOf(const gameplay::ProjectileTable& table, std::string_view weapon)
    {
        const gameplay::ProjectileTable::Projectile* const projectile = table.Find(*black::ResourceKey::Encode(weapon));
        return projectile ? projectile->Speed : -1.f;
    }

    /// @param text A table's JSON.
    /// @param what What makes it unusable.
    void Refused(std::string_view text, const char* what)
    {
        const auto table = gameplay::ProjectileTable::Parse(text);
        Check(!table.has_value(), what);
        Check(table.has_value() || !table.error().empty(), "a refusal says why");
    }
}

/// @param count Arguments.
/// @param arguments The shipped table's path after the program's.
/// @return The number of failed checks.
int main(int count, char** arguments)
{
    if (count != 2)
    {
        std::fprintf(stderr, "usage: GameplayProjectileTableTests projectiles.json\n");
        return 1;
    }
    const auto shipped = gameplay::ProjectileTable::Read(arguments[1]);
    Check(shipped.has_value(), "the shipped table reads");
    if (!shipped)
    {
        std::fprintf(stderr, "%s\n", shipped.error().c_str());
    }
    else
    {
        Check(shipped->GetCount() == 15, "the shipped table lists fifteen weapons");
        Check(SpeedOf(*shipped, "BG1_PST") == 425.f && SpeedOf(*shipped, "BG1_SNR") == 940.f, "the shipped speeds are in metres per second");
        Check(SpeedOf(*shipped, "BG1_RPG") < 0.f, "an unlisted weapon has no entry");
        const gameplay::ProjectileTable::Projectile* const sniper = shipped->Find(*black::ResourceKey::Encode("BG1_SNR"));
        Check(sniper && sniper->Diameter == 7.82f * 0.001f && sniper->Length == 35.6f * 0.001f, "the shipped calibres are in metres");
    }

    const auto calibred = gameplay::ProjectileTable::Parse(R"({ "weapons": { "BG1_M16": { "speed": 948, "diameter": 5.7, "length": 23 }, "BG1_RPG": { "speed": 144 } } })");
    Check(calibred.has_value(), "a table with and without calibres reads");
    if (calibred)
    {
        const gameplay::ProjectileTable::Projectile* const rifle = calibred->Find(*black::ResourceKey::Encode("BG1_M16"));
        const gameplay::ProjectileTable::Projectile* const rocket = calibred->Find(*black::ResourceKey::Encode("BG1_RPG"));
        Check(rifle && rifle->Diameter == 5.7f * 0.001f && rifle->Length == 23.f * 0.001f, "a calibre reads in metres");
        Check(rocket && rocket->Diameter == 0.f && rocket->Length == 0.f, "an entry without a calibre has none");
    }

    const auto parsed = gameplay::ProjectileTable::Parse(R"({ "weapons": { "bg1_ak1": { "speed": 715.5 }, "BG1_SNR": { "name": "WA2000", "speed": 910 } } })");
    Check(parsed.has_value(), "a table without names reads");
    Check(parsed && SpeedOf(*parsed, "BG1_AK1") == 715.5f, "a lowercase name keys as the game's");
    Check(parsed && parsed->Find(*black::ResourceKey::Encode("BG1_SNR"))->Weapon == "BG1_SNR", "an entry keeps its name as written");
    Check(gameplay::ProjectileTable::Parse(R"({ "weapons": {} })").has_value(), "an empty table reads");

    Refused("{ \"weapons\": ", "invalid JSON");
    Refused(R"([])", "a root that is not an object");
    Refused(R"({ "weapon": {} })", "a root without weapons");
    Refused(R"({ "weapons": {}, "speed": 1 })", "a root with another field");
    Refused(R"({ "weapons": { "BG1_PST_LONGER": { "speed": 1 } } })", "a name past twelve characters");
    Refused(R"({ "weapons": { "BG1.PST": { "speed": 1 } } })", "a name with a character the game does not key");
    Refused(R"({ "weapons": { "BG1_PST": 425 } })", "an entry that is not an object");
    Refused(R"({ "weapons": { "BG1_PST": { "sped": 425 } } })", "an unknown field");
    Refused(R"({ "weapons": { "BG1_PST": { "name": 1, "speed": 425 } } })", "a name that is not a string");
    Refused(R"({ "weapons": { "BG1_PST": { "name": "DC3" } } })", "a missing speed");
    Refused(R"({ "weapons": { "BG1_PST": { "speed": "425" } } })", "a speed that is not a number");
    Refused(R"({ "weapons": { "BG1_PST": { "speed": 0 } } })", "a zero speed");
    Refused(R"({ "weapons": { "BG1_PST": { "speed": -425 } } })", "a negative speed");
    Refused(R"({ "weapons": { "BG1_PST": { "speed": 1e300 } } })", "a speed past a float");
    Refused(R"({ "weapons": { "BG1_PST": { "speed": 425 }, "bg1_pst": { "speed": 400 } } })", "two names with one key");
    Refused(R"({ "weapons": { "BG1_PST": { "speed": 425, "diameter": 9 } } })", "a diameter without a length");
    Refused(R"({ "weapons": { "BG1_PST": { "speed": 425, "length": 15.6 } } })", "a length without a diameter");
    Refused(R"({ "weapons": { "BG1_PST": { "speed": 425, "diameter": 0, "length": 15.6 } } })", "a zero diameter");
    Refused(R"({ "weapons": { "BG1_PST": { "speed": 425, "diameter": 9, "length": "15.6" } } })", "a length that is not a number");

    Check(!gameplay::ProjectileTable::Read("/nonexistent/projectiles.json").has_value(), "a missing file is refused");
    return failures;
}
