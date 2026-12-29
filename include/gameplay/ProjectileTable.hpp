#pragma once

#include <gameplay/Export.hpp>

#include <runner/package/Path.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace gameplay
{
    /// The speed and calibre of each weapon's projectiles, by the weapon's name in the game.
    ///
    /// The table is a JSON object whose "weapons" object maps a weapon's name in the game, as BG1_PST, to an
    /// object with its "speed" in metres per second, optionally the bullet's "diameter" and "length" in millimetres,
    /// both or neither, an optional "round" for muzzle audio and an optional human-readable "name".
    class GAMEPLAY_API ProjectileTable
    {
    public:
        /// Starts without projectile records.
        ProjectileTable() = default;
        /// Transfers the table and its per-weapon logging state.
        ProjectileTable(ProjectileTable&&) = default;
        /// Replaces the table with another owner's records.
        /// @return This table after the transfer.
        ProjectileTable& operator=(ProjectileTable&&) = default;
        /// Per-weapon atomic flags cannot be copied.
        ProjectileTable(const ProjectileTable&) = delete;
        /// Each weapon's logging state has one owner.
        ProjectileTable& operator=(const ProjectileTable&) = delete;

        /// Where the table is in the mod's folder.
        static constexpr std::string_view Asset = "assets/projectiles.json";

        /// Baked geometry and audio scales for the weapon and round pairs.
        static constexpr std::string_view MuzzleAsset = "assets/guns.json";

        /// Inputs for the muzzle report, independent of the projectile's shock wave.
        struct Muzzle
        {
            float BarrelLength;  ///< Estimated span along the first-person model's forward axis in model units.
            float PressureScale; ///< Relative audio amplitude for this round in this weapon.
        };

        /// A weapon's projectiles.
        struct Projectile
        {
            std::string Weapon;                         ///< The weapon's name in the game, as the table gives it.
            float Speed;                                ///< Metres per second.
            float Diameter;                             ///< The bullet's diameter in metres, or zero where the table gives no calibre.
            float Length;                               ///< The bullet's length in metres, or zero where the table gives no calibre.
            std::string Round;                          ///< Round identifier or empty for an unprofiled projectile.
            std::optional<Muzzle> Blast = std::nullopt; ///< Populated only for an exact weapon and round match.
            /// Whether a shot of the weapon was logged: the first is, to show which speeds took effect.
            mutable std::atomic_flag Logged;
        };

        /// Reads a table.
        ///
        /// @param text The table's JSON.
        /// @return The table, or what makes the text unusable: invalid JSON, a weapon name the game cannot key,
        ///         two names with one key, an unknown field, a speed, diameter or length that is not a positive
        ///         number, or a diameter without a length or the reverse.
        static std::expected<ProjectileTable, std::string> Parse(std::string_view text);

        /// Reads a table from a file.
        ///
        /// @param file The table's file.
        /// @return The table, or why the file cannot be read or used.
        static std::expected<ProjectileTable, std::string> Read(const runner::package::Path& file);

        /// Joins the optional muzzle catalog at startup before any shot hooks run.
        ///
        /// @param file The baked gun measurements and round-specific levels.
        /// @return Number of matched profiles or an error leaving the table unchanged.
        std::expected<std::size_t, std::string> LoadMuzzles(const runner::package::Path& file);

        /// @param weapon A weapon's name as the game keys it (black::WeaponDefinition::Name).
        /// @return Its projectiles, or null for a weapon the table leaves out.
        const Projectile* Find(std::uint64_t weapon) const noexcept;

        /// @return The number of weapons the table lists.
        std::size_t GetCount() const noexcept
        {
            return projectiles.size();
        }

    private:
        std::unordered_map<std::uint64_t, Projectile> projectiles; ///< By the weapon's key.
    };
}
