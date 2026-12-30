#include <gameplay/encounters/EncounterPlan.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>

namespace gameplay::encounters
{
    /// Positions in the USA campaign. Only the keys of the retail objects are needed at run time.
    namespace
    {
        constexpr auto Uzi = *black::ResourceKey::Encode("BG1_SMG");       ///< Uzi.
        constexpr auto G36C = *black::ResourceKey::Encode("BG1_ASR");      ///< G36C.
        constexpr auto SPAS12 = *black::ResourceKey::Encode("BG1_SHG");    ///< SPAS-12.
        constexpr auto P90 = *black::ResourceKey::Encode("BG1_P90");       ///< P90.
        constexpr auto AK47 = *black::ResourceKey::Encode("BG1_AK1");      ///< AK-47.
        constexpr auto Remington = *black::ResourceKey::Encode("BG1_RM1"); ///< Remington 870.
        constexpr auto MAC10 = *black::ResourceKey::Encode("BG1_SM3");     ///< MAC-10.
        constexpr auto MP5 = *black::ResourceKey::Encode("BG1_MP1");       ///< MP5.

        /// Grouped by disc unit. Each key pair is in BLACK's low-word-first order.
        ///
        /// @note The area, original output and source identify the fight in the USA StUnit files.
        ///       The feet and bearings are new, checked against the collision and visible meshes.
        ///       See docs/encounters.md for the survey and the intended lines of fire.
        constexpr Post Defenders[] = {
            // Veblensk City Street.
            { 0, 1, 1, { 0x5038CBE7, 0x72AE2D2C }, { 0x5038CBE8, 0x72AE2D2C }, { 0x5039BEE4, 0x72AE2D2C }, 0, Uzi, { -43.3327f, -3.5655f, 30.3297f, 15.59f }, 3.f },
            { 0, 1, 2, { 0x5039ABD2, 0x72AE2D2C }, { 0x5038DE09, 0x72AE2D2C }, { 0x5039CB64, 0x72AE2D2C }, 1, G36C, { -148.4285f, -3.5711f, 36.0553f, 79.56f }, 5.f },

            // Treneska Border Crossing.
            { 1, 1, 1, { 0x3138ABE3, 0x72AE3322 }, { 0x3138ABE4, 0x72AE3322 }, { 0x3138AC34, 0x72AE3322 }, 1, Uzi, { -19.8247f, 1.9526f, 87.5128f, 97.54f }, 4.f },
            { 1, 1, 2, { 0x3138B1D0, 0x72AE3322 }, { 0x3138B1D1, 0x72AE3322 }, { 0x3138B1F6, 0x72AE3322 }, 1, SPAS12, { -57.3866f, 2.0753f, 57.9769f, 9.49f }, 3.f },

            // Naszran Town.
            { 5, 1, 1, { 0x1237D73B, 0x72AE3918 }, { 0x1237D762, 0x72AE3918 }, { 0x1237D762, 0x72AE3918 }, 1, Uzi, { -20.5034f, 1.5559f, -160.8547f, 170.56f }, 4.f },
            { 5, 3, 1, { 0xFA80DD3E, 0x72AE3919 }, { 0xFA80DE09, 0x72AE3919 }, { 0xFA80DE07, 0x72AE3919 }, 1, G36C, { 18.7004f, 10.1924f, 90.5406f, 252.36f }, 5.f },
            { 5, 5, 1, { 0xE2C7B7A9, 0x72AE391B }, { 0xE2C7CA90, 0x72AE391B }, { 0xE2C7B86B, 0x72AE391B }, 2, SPAS12, { -39.9238f, 5.6714f, 236.2816f, 198.14f }, 3.f },
            { 5, 7, 1, { 0xCB0FD764, 0x72AE391D }, { 0xCB0FE33E, 0x72AE391D }, { 0xCB0FDD23, 0x72AE391D }, 1, G36C, { -64.0368f, 9.6278f, 307.7609f, 87.12f }, 5.f },
            { 5, 7, 2, { 0xCB0FDE3E, 0x72AE391D }, { 0xCB0FDE44, 0x72AE391D }, { 0xCB0FE9AB, 0x72AE391D }, 1, Uzi, { -30.382f, 12.5795f, 376.7607f, 175.01f }, 3.f },

            // Naszran Foundry.
            { 3, 1, 1, { 0xD437E3E2, 0x72AE4503 }, { 0xF338CAD2, 0x72AE3F0D }, { 0xF338C559, 0x72AE3F0D }, 0, P90, { 95.7583f, 17.5776f, 81.6144f, 103.5f }, 5.f },
            { 3, 3, 1, { 0xDB7FEA6E, 0x72AE3F0F }, { 0xDB7FEA4C, 0x72AE3F0F }, { 0xDB80BE51, 0x72AE3F0F }, 0, P90, { -82.0773f, -1.9842f, 295.2857f, 183.89f }, 5.f },
            { 3, 3, 2, { 0xDB80BF64, 0x72AE3F0F }, { 0xDB80BF65, 0x72AE3F0F }, { 0xDB80CAAC, 0x72AE3F0F }, 2, SPAS12, { -94.1051f, 0.0147f, 348.6196f, 165.03f }, 3.f },
            { 3, 5, 1, { 0xA4C7DD4C, 0x72AE4507 }, { 0xA4C7DD2A, 0x72AE4507 }, { 0xA4C7DD2A, 0x72AE4507 }, 1, P90, { -188.3713f, 1.0371f, 409.7861f, 182.58f }, 4.f },
            { 3, 5, 2, { 0xC3C8AC0B, 0x72AE3F11 }, { 0xC3C8AC09, 0x72AE3F11 }, { 0xC3C8AC09, 0x72AE3F11 }, 5, G36C, { -214.5985f, -2.9607f, 435.4929f, 206.36f }, 4.f },

            // Tivliz Asylum.
            { 4, 1, 1, { 0xD438B1F7, 0x72AE4503 }, { 0xD438B925, 0x72AE4503 }, { 0xD437E9CC, 0x72AE4503 }, 1, G36C, { -173.4163f, 18.756f, -33.775f, 184.73f }, 5.f },
            { 4, 1, 2, { 0xD438AB8C, 0x72AE4503 }, { 0xD438AB8E, 0x72AE4503 }, { 0xD438AB91, 0x72AE4503 }, 1, Uzi, { -200.0734f, 19.1048f, -7.2144f, 52.49f }, 3.f },
            { 4, 3, 1, { 0xBC7FC450, 0x72AE4505 }, { 0xBC7FC451, 0x72AE4505 }, { 0xBC7FCB59, 0x72AE4505 }, 1, Uzi, { -283.7779f, 27.801f, 5.0655f, 97.07f }, 4.f },
            { 4, 3, 2, { 0xBC7FD144, 0x72AE4505 }, { 0xBC7FD124, 0x72AE4505 }, { 0xBC7FD07B, 0x72AE4505 }, 2, SPAS12, { -301.167f, 24.0473f, -17.9836f, 2.89f }, 3.f },

            // Vratska Dockyard.
            { 6, 1, 1, { 0xB538B8D5, 0x72AE4AF9 }, { 0xB538B8D6, 0x72AE4AF9 }, { 0xB538E382, 0x72AE4AF9 }, 1, G36C, { 2.7812f, 8.2697f, 165.5196f, 91.75f }, 4.f },
            { 6, 1, 2, { 0xB537E3DB, 0x72AE4AF9 }, { 0xB537E393, 0x72AE4AF9 }, { 0xB538D7C4, 0x72AE4AF9 }, 1, AK47, { 25.8973f, 2.212f, 77.4759f, 29.15f }, 5.f },
            { 6, 1, 3, { 0xB538AB91, 0x72AE4AF9 }, { 0xB538AB8D, 0x72AE4AF9 }, { 0xB538E3A4, 0x72AE4AF9 }, 1, Uzi, { -24.532f, 8.2697f, 92.0169f, 348.54f }, 3.f },
            { 6, 1, 4, { 0xB538C52C, 0x72AE4AF9 }, { 0xB538D817, 0x72AE4AF9 }, { 0xB538C509, 0x72AE4AF9 }, 1, Uzi, { 16.8465f, 3.0207f, 49.4559f, 345.87f }, 4.f },
            { 6, 3, 1, { 0x9D7FD7AD, 0x72AE4AFB }, { 0x9D7FD735, 0x72AE4AFB }, { 0x9D7FDD4E, 0x72AE4AFB }, 2, Remington, { 53.5225f, 8.8343f, -81.8026f, 50.99f }, 3.f },
            { 6, 5, 1, { 0x85C7EA1E, 0x72AE4AFD }, { 0x85C7EAC1, 0x72AE4AFD }, { 0x85C7EABF, 0x72AE4AFD }, 1, Uzi, { 127.644f, 2.0289f, -111.8246f, 235.48f }, 3.f },
            { 6, 5, 2, { 0x85C7D784, 0x72AE4AFD }, { 0x85C7D70F, 0x72AE4AFD }, { 0x85C7E340, 0x72AE4AFD }, 2, Remington, { 207.2555f, 2.0289f, -76.3603f, 273.07f }, 3.f },

            // Graznei Bridge.
            { 7, 1, 1, { 0x9637EAC3, 0x72AE50EF }, { 0x9638D185, 0x72AE50EF }, { 0x9638D0E3, 0x72AE50EF }, 1, Uzi, { -156.5954f, 0.3199f, -119.4921f, 283.53f }, 4.f },
            { 7, 1, 2, { 0x9638B80F, 0x72AE50EF }, { 0x9638B833, 0x72AE50EF }, { 0x9638B811, 0x72AE50EF }, 1, G36C, { -37.8205f, 0.3564f, -128.984f, 278.22f }, 5.f },
            { 7, 3, 1, { 0x7E7FDDF4, 0x72AE50F1 }, { 0x7E7FDE14, 0x72AE50F1 }, { 0x7E80D727, 0x72AE50F1 }, 1, G36C, { 57.5704f, -5.1885f, -111.7012f, 283.57f }, 4.f },
            { 7, 3, 2, { 0x7E80C4DC, 0x72AE50F1 }, { 0x7E80C4BA, 0x72AE50F1 }, { 0x7E80CAFA, 0x72AE50F1 }, 2, Remington, { 152.3632f, 0.3962f, -119.8942f, 283.83f }, 3.f },

            // Spetriniv Gulag.
            { 8, 1, 1, { 0x7738B886, 0x72AE56E5 }, { 0x7738B883, 0x72AE56E5 }, { 0x7738C506, 0x72AE56E5 }, 1, MAC10, { -166.6726f, -13.9013f, -218.5156f, 134.44f }, 4.f },
            { 8, 1, 2, { 0x7737EA6B, 0x72AE56E5 }, { 0x5837D07E, 0x72AE5CDB }, { 0x7738BE02, 0x72AE56E5 }, 1, Uzi, { -78.451f, -16.2511f, -205.0101f, 252.52f }, 4.f },
            { 8, 1, 3, { 0x7738ACA6, 0x72AE56E5 }, { 0x7737EA95, 0x72AE56E5 }, { 0x7738BE4C, 0x72AE56E5 }, 2, Remington, { -132.6819f, -6.2566f, -196.7285f, 313.75f }, 3.f },
            { 8, 3, 1, { 0x407FB18E, 0x72AE5CDD }, { 0x407FB1B6, 0x72AE5CDD }, { 0x407FB191, 0x72AE5CDD }, 2, Remington, { -12.3548f, -23.2549f, -108.3076f, 286.16f }, 3.f },
            { 8, 3, 2, { 0x407FB22D, 0x72AE5CDD }, { 0x407FB22E, 0x72AE5CDD }, { 0x407FB209, 0x72AE5CDD }, 1, Uzi, { 15.2741f, -23.2549f, -126.852f, 276.18f }, 4.f },
            { 8, 5, 1, { 0x28C7B7A6, 0x72AE5CDF }, { 0x28C7B77E, 0x72AE5CDF }, { 0x28C7B895, 0x72AE5CDF }, 1, Uzi, { 171.0246f, -23.2549f, -230.6669f, 313.98f }, 5.f },
            { 8, 5, 2, { 0x28C7BE60, 0x72AE5CDF }, { 0x28C7BDC0, 0x72AE5CDF }, { 0x28C7BEAB, 0x72AE5CDF }, 1, MP5, { 160.7392f, -31.4336f, -67.9937f, 300.29f }, 3.f },
            { 8, 5, 3, { 0x28C7BE88, 0x72AE5CDF }, { 0x47C7CB2C, 0x72AE56E9 }, { 0x47C7CB2D, 0x72AE56E9 }, 1, MAC10, { 229.1244f, -31.2475f, -65.7798f, 285.82f }, 4.f },
            { 8, 5, 4, { 0x28C7C44D, 0x72AE5CDF }, { 0x47C7D0AA, 0x72AE56E9 }, { 0x47C7D0AA, 0x72AE56E9 }, 1, Uzi, { 271.3342f, -31.1742f, -127.2888f, 344.35f }, 5.f },
        };
    }

    std::span<const Post> EncounterPlan::GetPosts(std::uint8_t level, int unit) noexcept
    {
        const auto group = [=](const Post& post)
        {
            return post.Level == level && post.Unit == unit;
        };
        const auto first = std::ranges::find_if(Defenders, group);
        return { first, std::find_if_not(first, std::end(Defenders), group) };
    }

    const Post* EncounterPlan::Find(black::ScriptKey key) noexcept
    {
        if (key[1] != Post::SpawnDomain)
            return nullptr;
        const auto posts = GetPosts(static_cast<std::uint8_t>(key[0] >> 16), static_cast<std::uint8_t>(key[0] >> 8));
        const auto found = std::ranges::find(posts, key, &Post::GetKey);
        return found != posts.end() ? &*found : nullptr;
    }

    std::expected<void, std::string_view> EncounterPlan::Install(foundry::script::UnitScript& script, std::span<const Post> posts)
    {
        using namespace foundry::script;
        if (posts.empty() || posts.size() > Limit)
            return std::unexpected("invalid post count");
        std::array<Addition<black::HoldRecord>, Limit> holds = {};
        std::array<Addition<black::SpawnRecord>, Limit> spawns = {};
        std::array<Link, Limit> links = {};
        for (std::size_t i = 0; i < posts.size(); ++i)
        {
            const auto& post = posts[i];
            const auto* area = script.GetArea(post.Area);
            const auto* source = script.GetSpawn(post.Source);
            if (!area || area->Armed != 1 || area->Mode || area->Action || !std::ranges::contains(script.GetLinks(post.Area), post.Output))
                return std::unexpected("unexpected area or missing original edge");
            if (!source || source->Class != post.Class || source->Enabled || source->Tag || source->Mode || source->Count != 1 || !(source->Difficulties & 4))
                return std::unexpected("unexpected infantry template");

            // An independent hold keeps the soldier in front of the approach. Never inherit
            // a named objective, a patrol route, a grenade script or a second death signal.
            black::HoldRecord hold = {};
            hold.Placement = post.Placement;
            hold.Radius = post.Radius;
            hold.Animations = black::HoldRecord::NoAnimations;
            hold.Unknown45 = 2;
            holds[i] = { post.GetOrder(), hold };
            auto spawn = *source;
            spawn.Links = 0;
            spawn.LinkCount = 0;
            spawn.Placement = post.Placement;
            spawn.Order = post.GetOrder();
            spawn.Weapon = { static_cast<std::uint32_t>(post.Weapon), static_cast<std::uint32_t>(post.Weapon >> 32) };
            spawn.Targets = 0;
            spawn.Routes = 0;
            spawn.TargetCount = 0;
            spawn.RouteCount = 0;
            spawn.Interval = 0.f;
            spawn.Delay = 0.f;
            spawn.Difficulties = 4;
            spawn.GrenadeCount = 0;
            spawn.ThrowsGrenades = 0;
            spawns[i] = { post.GetKey(), spawn };
            links[i] = { post.Area, post.GetKey() };
        }
        return script.Apply({
            .Holds = std::span(holds).first(posts.size()),
            .Spawns = std::span(spawns).first(posts.size()),
            .Links = std::span(links).first(posts.size()),
        });
    }
}
