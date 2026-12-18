#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

namespace gameplay
{
    /// The speed and calibre of each weapon's projectiles, by the weapon's name in the game.
    ///
    /// The table is a JSON object whose "weapons" object maps a weapon's name in the game, as BG1_PST, to an
    /// object with its "speed" in metres per second, optionally the bullet's "diameter" and "length" in millimetres,
    /// both or neither, and, for people reading the file, an optional "name".
    class ProjectileTable
    {
    public:
        /// Where the table is in the mod's folder.
        static constexpr std::string_view Asset = "assets/projectiles.json";

        /// A weapon's projectiles.
        struct Projectile
        {
            std::string Weapon; ///< The weapon's name in the game, as the table gives it.
            float Speed;        ///< Metres per second.
            float Diameter;     ///< The bullet's diameter in metres, or zero where the table gives no calibre.
            float Length;       ///< The bullet's length in metres, or zero where the table gives no calibre.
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
        static std::expected<ProjectileTable, std::string> Read(const std::filesystem::path& file);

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
