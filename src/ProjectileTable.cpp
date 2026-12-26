#include <gameplay/ProjectileTable.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <nlohmann/json.hpp>

#include <format>
#include <limits>
#include <optional>
#include <runner/package/Input.hpp>
#include <sstream>

namespace gameplay
{
    namespace
    {
        /// The table's diameters and lengths are in millimetres.
        constexpr float MetresPerMillimetre = 0.001f;

        /// @param entry A weapon's entry.
        /// @param field One of its fields, which it has.
        /// @return The field's value, or why it is not a positive number that fits a float.
        std::expected<float, std::string> ReadPositive(const nlohmann::json& entry, const char* field)
        {
            const nlohmann::json& value = entry.at(field);
            if (!value.is_number())
            {
                return std::unexpected(std::format("{} not a number", field));
            }
            const double number = value.get<double>();
            if (!(number > 0.0 && number <= std::numeric_limits<float>::max()))
            {
                return std::unexpected(std::format("{} {} not a positive float", field, number));
            }
            return static_cast<float>(number);
        }
    }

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
                if (field != "speed" && field != "diameter" && field != "length" && field != "round" && field != "name")
                {
                    return std::unexpected(std::format("weapon {}: unknown field {}", weapon, field));
                }
            }
            if (entry.contains("name") && !entry["name"].is_string())
            {
                return std::unexpected(std::format("weapon {}: name not a string", weapon));
            }
            if (entry.contains("round") && (!entry["round"].is_string() || entry["round"] == "" || entry["round"].get_ref<const std::string&>().find('\0') != std::string::npos))
            {
                return std::unexpected(std::format("weapon {}: expected a nonempty round ID", weapon));
            }
            if (!entry.contains("speed"))
            {
                return std::unexpected(std::format("weapon {}: speed missing", weapon));
            }
            if (entry.contains("diameter") != entry.contains("length"))
            {
                return std::unexpected(std::format("weapon {}: diameter and length not given together", weapon));
            }
            const std::expected<float, std::string> speed = ReadPositive(entry, "speed");
            const std::expected<float, std::string> diameter = entry.contains("diameter") ? ReadPositive(entry, "diameter") : 0.f;
            const std::expected<float, std::string> length = entry.contains("length") ? ReadPositive(entry, "length") : 0.f;
            for (const std::expected<float, std::string>* value : { &speed, &diameter, &length })
            {
                if (!value->has_value())
                {
                    return std::unexpected(std::format("weapon {}: {}", weapon, value->error()));
                }
            }
            const auto [found, added] = table.projectiles.try_emplace(*key, weapon, *speed, *diameter * MetresPerMillimetre, *length * MetresPerMillimetre, entry.value("round", std::string{}));
            if (!added)
            {
                return std::unexpected(std::format("weapons {} and {}: one game name", found->second.Weapon, weapon));
            }
        }
        return table;
    }

    std::expected<ProjectileTable, std::string> ProjectileTable::Read(const runner::package::Path& file)
    {
        runner::package::Input stream(file, std::ios::binary);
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

    std::expected<std::size_t, std::string> ProjectileTable::LoadMuzzles(const runner::package::Path& file)
    {
        runner::package::Input stream(file, std::ios::binary);
        if (!stream)
        {
            return std::unexpected("cannot open");
        }
        try
        {
            const auto document = nlohmann::json::parse(stream);
            const auto& weapons = document.at("weapons");
            if (!weapons.is_object())
            {
                return std::unexpected("expected a weapons object");
            }
            // Stage the join so a bad entry cannot leave a partially updated table.
            std::unordered_map<std::uint64_t, Muzzle> profiles;
            for (const auto& [name, gun] : weapons.items())
            {
                const auto key = black::ResourceKey::Encode(name);
                if (!key)
                {
                    return std::unexpected(std::format("invalid weapon {}", name));
                }
                const Projectile* projectile = Find(*key);
                if (!projectile || projectile->Round.empty())
                {
                    continue;
                }
                const auto& levels = gun.at("pressure_scale");
                if (!levels.is_object())
                {
                    return std::unexpected(std::format("weapon {}: expected a pressure_scale object", name));
                }
                if (!levels.contains(projectile->Round))
                {
                    continue;
                }
                const auto length = ReadPositive(gun.at("barrel"), "length");
                const auto scale = ReadPositive(levels, projectile->Round.c_str());
                if (!length || !scale || !(*length > 0.f && *scale > 0.f))
                {
                    return std::unexpected(std::format("weapon {}: invalid muzzle audio parameters", name));
                }
                if (!profiles.try_emplace(*key, *length, *scale).second)
                {
                    return std::unexpected(std::format("duplicate muzzle profile for {}", name));
                }
            }
            for (auto& [key, projectile] : projectiles)
            {
                const auto profile = profiles.find(key);
                projectile.Blast = profile == profiles.end() ? std::nullopt : std::optional(profile->second);
            }
            return profiles.size();
        }
        catch (const nlohmann::json::exception& error)
        {
            return std::unexpected(std::format("invalid muzzle catalog: {}", error.what()));
        }
    }

    const ProjectileTable::Projectile* ProjectileTable::Find(std::uint64_t weapon) const noexcept
    {
        const auto found = projectiles.find(weapon);
        return found != projectiles.end() ? &found->second : nullptr;
    }
}
