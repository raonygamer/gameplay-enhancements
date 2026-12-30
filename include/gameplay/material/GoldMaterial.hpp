#pragma once

#include <gameplay/Export.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace runner
{
    class Disc;
}

namespace gameplay::material
{
    /// An authored gold finish for each of BLACK's original weapon layouts.
    /// The package contains UV boundaries and line art only. All texture reads,
    /// separation and filtering run on the material worker, outside the scene hook.
    class GAMEPLAY_API GoldMaterial
    {
    public:
        /// Mapping between a draw on the standard model and a local silver atlas.
        struct Atlas
        {
            std::uint64_t Target; ///< Standard map fingerprint in the texture cache.
            std::uint64_t Source; ///< Original silver texels, before any filtering.
            unsigned Offset;      ///< Start of compressed texels within the disc file.
            unsigned Level;       ///< Campaign directory containing a complete copy.
            unsigned Width;       ///< Source width in texels.
            unsigned Height;      ///< Source height in texels.
            unsigned Format;      ///< NV2A texture format of the donor.
        };

        /// Separate skins for the skinned weapon and its rigid world geometry.
        struct Weapon
        {
            std::string_view Name;   ///< Base definition key including BG1_.
            std::string_view Silver; ///< Silver disc filename key.
            Atlas Held;              ///< First-person atlas.
            Atlas World;             ///< Both detail levels of the dropped or carried model.
        };

        /// @note The first-person files and stage dictionaries use different UV layouts.
        /// The bonus rifle already uses M45. The two launchers use their steel atlas
        /// in both sets. File offsets are accepted only with a matching source hash.
        static constexpr std::array Weapons = {
            Weapon{ "BG1_PST", "PS5", { 0x811E134A44C97ADAULL, 0xD76FF965681D8BE6ULL, 0x200, 0, 256, 256, 15 }, { 0xB39C9C33F271E822ULL, 0xA408F813C8333136ULL, 0x35700, 0, 64, 128, 14 } },
            Weapon{ "BG1_MGN", "MG5", { 0x9951C41F122D90CCULL, 0xE616E8DC97B91CB5ULL, 0x200, 3, 256, 256, 15 }, { 0xC98C543184171BF6ULL, 0xB6478F66011A8F15ULL, 0x37500, 3, 64, 128, 12 } },
            Weapon{ "BG1_AK1", "AK5", { 0x2BD5FFCBBE6E8A83ULL, 0x8746C40114751477ULL, 0x200, 0, 256, 256, 15 }, { 0x6B00BCE0DE4F2F22ULL, 0xE14C4C6E3AEDD0FCULL, 0x23500, 0, 128, 128, 14 } },
            Weapon{ "BG1_MP1", "MP5", { 0x3FFDFDF139DE7EE2ULL, 0x6423C6A2B0C7373EULL, 0x200, 4, 256, 256, 15 }, { 0xB5FCB5CBD027D0C6ULL, 0x97932A12C718A8B9ULL, 0x38080, 4, 128, 128, 14 } },
            Weapon{ "BG1_ASR", "AS5", { 0x66748D9632AE3B7DULL, 0x765C69253558E2D5ULL, 0x200, 0, 256, 256, 15 }, { 0xAEEFED17D6849DF3ULL, 0x61A8D1F39A58288BULL, 0x27580, 0, 256, 128, 14 } },
            Weapon{ "BG1_SM3", "MC5", { 0x301FB30EC1EE32B4ULL, 0x4246D48BDBBF105FULL, 0x200, 6, 256, 256, 15 }, { 0xBDCEE313E438D3F9ULL, 0x437C0617BEA4938FULL, 0x34A80, 6, 128, 128, 14 } },
            Weapon{ "BG1_HVY", "HV5", { 0x7400AE06D83679BDULL, 0x1CD420DCF8F340FFULL, 0x200, 0, 256, 256, 15 }, { 0x5F2762515E5683DAULL, 0xE318209127D28267ULL, 0x31680, 0, 128, 128, 14 } },
            Weapon{ "BG1_RM1", "RM5", { 0x89EB69675928CE04ULL, 0xA7CA54515011608FULL, 0x200, 6, 256, 256, 15 }, { 0x86B8300AFBCFFB31ULL, 0x054C0AD298A2F479ULL, 0x38B00, 6, 128, 128, 14 } },
            Weapon{ "BG1_P90", "P95", { 0xA872E2B5CAD93BFCULL, 0x83CA3E6B64842F2FULL, 0x200, 3, 256, 256, 15 }, { 0x053CF5CC0664960BULL, 0x15AC577260135DCCULL, 0x38580, 3, 128, 128, 14 } },
            Weapon{ "BG1_SNR", "SN5", { 0x4AFF5FF4651BEEEFULL, 0xB24C1B107DDC2775ULL, 0x200, 0, 512, 256, 15 }, { 0xD281FA51CE08E821ULL, 0x3D0C4CDFBBF3E620ULL, 0x41900, 0, 64, 128, 14 } },
            Weapon{ "BG1_M16", "M45", { 0xC528A83CC20B4B49ULL, 0x4BAFFAD3D445E7E3ULL, 0x200, 4, 256, 256, 15 }, { 0xD09F7862420D46A8ULL, 0x8B9483A08F479B72ULL, 0x34F80, 4, 128, 64, 14 } },
            Weapon{ "BG1_BNS", "BNS", { 0x4BAFFAD3D445E7E3ULL, 0x4BAFFAD3D445E7E3ULL, 0x4280, 0, 256, 256, 15 }, { 0x8B9483A08F479B72ULL, 0x8B9483A08F479B72ULL, 0x2F300, 0, 128, 64, 14 } },
            Weapon{ "BG1_RPG", "RPG", { 0x543D5FCC5D7D6A03ULL, 0x543D5FCC5D7D6A03ULL, 0x200, 0, 256, 256, 15 }, { 0x64442AD8F5174218ULL, 0x64442AD8F5174218ULL, 0x37480, 0, 128, 64, 14 } },
            Weapon{ "BG1_GRL", "GRL", { 0x80E912EE33B0BDF7ULL, 0x80E912EE33B0BDF7ULL, 0x200, 3, 256, 256, 15 }, { 0xAEE0DD8AC9CAE4E9ULL, 0xAEE0DD8AC9CAE4E9ULL, 0x2F100, 3, 128, 128, 14 } },
            Weapon{ "BG1_SHG", "SH5", { 0xD627E67E36DFFA43ULL, 0xD627E67E36DFFA43ULL, 0x200, 0, 256, 256, 15 }, { 0x591F9AB33207F6A4ULL, 0xCB6C90D7DD7D9587ULL, 0x39800, 0, 128, 128, 14 } },
            Weapon{ "BG1_SMG", "SM5", { 0x18F33F7F4D72E844ULL, 0xB482806218E9A850ULL, 0x200, 0, 256, 256, 15 }, { 0x36E400ED3F7BAC8FULL, 0x720D30D10E17174EULL, 0x3D880, 0, 128, 128, 14 } },
            Weapon{ "BG1_GK1", "GK5", { 0xB42004734B9836D6ULL, 0x1BFF4639A2009882ULL, 0x200, 1, 256, 256, 15 }, { 0x25DB3BF90CB58879ULL, 0x4780EC991F63252FULL, 0x2FF80, 1, 64, 128, 14 } },
        };

        /// @param model Encoded BLACK weapon definition.
        /// @return Weapon index or Weapons.size() for another model.
        static constexpr std::size_t Index(std::uint64_t model) noexcept
        {
            for (std::size_t i = 0; i < Weapons.size(); ++i)
                if (model == *black::ResourceKey::Encode(Weapons[i].Name))
                    return i;
            return Weapons.size();
        }

        /// A rigid model may carry either an original hand atlas or a stage atlas.
        struct Route
        {
            std::size_t Index; ///< Weapon record in Weapons.
            bool Stage;        ///< Use the separate stage UVs.
        };

        /// @param fingerprint Resolved BLACK texture identity.
        /// @param rigid Whether the draw uses world geometry.
        /// @return The material layout, empty for unrelated draws or a stage map on a hand.
        static std::optional<Route> Resolve(std::uint64_t fingerprint, bool rigid) noexcept;

        /// One chain per image for both skinned and rigid materials.
        struct Maps
        {
            unsigned Width = 0;                           ///< Width of level zero.
            unsigned Height = 0;                          ///< Height of level zero.
            unsigned Levels = 0;                          ///< Number of mip levels including level zero.
            bool Compressed = false;                      ///< BC3 blocks if set, otherwise BGRA8.
            std::array<std::vector<std::byte>, 2> Images; ///< Colour/reflectivity, followed by tangent slopes/roughness.
        };

        /// Available residency tiers, chosen independently of any graphics API.
        enum class Detail
        {
            Preview,      ///< Small BGRA8 pair for world and instant hand draws.
            PreviewBC3,   ///< Small BC3 pair with identical dimensions.
            Uncompressed, ///< Two BGRA8 chains up to 2048 texels wide.
            Compressed,   ///< Two BC3 chains up to 4096 texels wide.
        };

        /// @param input Authored boundary and engraving data from gold.mask.
        /// @return Whether all regions match the expected atlas sizes and identities.
        bool Read(std::istream& input);

        /// @param disc Mounted local game.
        /// @param index Index in Weapons.
        /// @param world Select the stage dictionary instead of the first-person file.
        /// @return Decoded BGRA pixels, empty for a missing or changed donor.
        static std::vector<std::uint32_t> Decode(const runner::Disc& disc, std::size_t index, bool world);

        /// @param index Index in Weapons.
        /// @param world Select the rigid world layout. World textures always use the small tier.
        /// @param pixels Native silver donor returned by Decode.
        /// @param detail Desired detail tier.
        /// @return Empty for invalid input, otherwise the complete upload chains.
        Maps Bake(std::size_t index, bool world, std::span<const std::uint32_t> pixels, Detail detail) const;

    private:
        /// Painted finish at four samples per axis in source UV space.
        struct Pattern
        {
            std::vector<std::uint8_t> Regions;       ///< Plating, untreated, dark controls and cleared engraving panels.
            std::array<std::uint16_t, 4> Stamp = {}; ///< Engraving rectangle in source texels.
        };

        std::array<std::array<Pattern, 2>, Weapons.size()> patterns; ///< Hand and world layout per weapon.
        std::vector<std::uint8_t> signature;                         ///< Shared coverage of the engraved mark.
    };
}
