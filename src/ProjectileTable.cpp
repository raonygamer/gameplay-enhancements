#include <gameplay/ProjectileTable.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <nlohmann/json.hpp>

#include <format>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>

namespace gameplay
{
    std::expected<ProjectileTable, std::string> ProjectileTable::Parse(std::string_view text)
    {
        nlohmann::json document;
        try
        {
            document = nlohmann::json::parse(text);
        }
        catch (const nlohmann::json::parse_error& error)
        {
            return std::unexpected(std::format("invalid JSON: {}", error.what()));
        }
        if (!document.is_object() || document.size() != 1 || !document.contains("weapons") || !document["weapons"].is_object())
        {
            return std::unexpected("expected an object with a weapons object alone");
        }
        ProjectileTable table;
        for (const auto& [weapon, entry] : document["weapons"].items())
        {
            const std::optional<std::uint64_t> key = black::ResourceKey::Encode(weapon);
            if (!key)
            {
                return std::unexpected(std::format("weapon {}: not a game name, up to {} of A-Z, 0-9, _, - and /", weapon, black::ResourceKey::Length));
            }
            if (!entry.is_object())
            {
                return std::unexpected(std::format("weapon {}: expected an object", weapon));
            }
            for (const auto& [field, value] : entry.items())
            {
                if (field != "speed" && field != "name")
                {
                    return std::unexpected(std::format("weapon {}: unknown field {}", weapon, field));
                }
            }
            if (entry.contains("name") && !entry["name"].is_string())
            {
                return std::unexpected(std::format("weapon {}: name not a string", weapon));
            }
            if (!entry.contains("speed") || !entry["speed"].is_number())
            {
                return std::unexpected(std::format("weapon {}: speed missing or not a number", weapon));
            }
            const double speed = entry["speed"].get<double>();
            if (!(speed > 0.0 && speed <= std::numeric_limits<float>::max()))
            {
                return std::unexpected(std::format("weapon {}: speed {} not a positive float", weapon, speed));
            }
            const auto [found, added] = table.projectiles.try_emplace(*key, weapon, static_cast<float>(speed));
            if (!added)
            {
                return std::unexpected(std::format("weapons {} and {}: one game name", found->second.Weapon, weapon));
            }
        }
        return table;
    }

    std::expected<ProjectileTable, std::string> ProjectileTable::Read(const std::filesystem::path& file)
    {
        std::ifstream stream(file, std::ios::binary);
        if (!stream)
        {
            return std::unexpected("cannot open");
        }
        std::ostringstream text;
        text << stream.rdbuf();
        if (stream.bad())
        {
            return std::unexpected("read failed");
        }
        return Parse(text.view());
    }

    const ProjectileTable::Projectile* ProjectileTable::Find(std::uint64_t weapon) const noexcept
    {
        const auto found = projectiles.find(weapon);
        return found != projectiles.end() ? &found->second : nullptr;
    }
}
