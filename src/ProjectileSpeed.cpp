#include <gameplay/ProjectileSpeed.hpp>

#include <gameplay/SniperShot.hpp>

#include <foundry/Logger.hpp>
#include <foundry/black/AI.hpp>
#include <foundry/black/Character.hpp>
#include <foundry/black/ResourceKey.hpp>
#include <foundry/black/Weapon.hpp>

#include <bjit/hook/Manager.hpp>

#include <tuple>

namespace gameplay
{
    namespace
    {
        using bjit::guest::Register;

        /// Sites, by what each is.
        enum Site : std::size_t
        {
            LaunchSpeed, ///< The bullet's launch storing its speed from XMM0, its frame in EBP.
            ImpactDelay, ///< The impact's delay storing its seconds from XMM0, its frame in EBP.
            Count,
        };

        /// Where the fire mode is in either routine's frame: its first argument.
        constexpr std::uint32_t FireModeArgument = 0x8;
        /// Where the impact's distance is in its routine's frame, in metres: its second argument.
        constexpr std::uint32_t DistanceArgument = 0xC;
    }

    /// @note The bullet's launch (0x1DB7B0) stores its fourth argument, the speed in m/s, at the bullet's +0x7C
    ///       (0x1DB84A), which its frame update (0x1E26FC) moves it by per second. The impact's delay (0x1BAA40)
    ///       stores its second argument, the distance, times 1/144 (0x295E2C) as the seconds the impact waits
    ///       (0x1BAA8C). The dead copy of the launch at 0x1DB730 returns with ret 0x10.
    constinit const std::array<foundry::game::CodeSite, 2> ProjectileSpeed::Sites = { {
        { { 0x001DB84A }, "F3 0F 11 46 7C E8 ? ? ? ? B0 01 5E 8B E5 5D C2 14 00" },
        { { 0x001BAA8C }, "F3 0F 11 40 24 F3 0F 10 45 10 88 50 2D" },
    } };

    static_assert(Site::Count == std::tuple_size_v<decltype(ProjectileSpeed::Sites)>);

    /// @note BG1_SNR skips the ordinary distance queue at 0x1DC3A5. After the sound and flash the sniping
    ///       behaviour in EDI adds the frame delta to its timer (+0x74), then compares it to 0.5 (0x295C6C).
    constinit const foundry::game::CodeSite ProjectileSpeed::SniperClock = { { 0x001AC182 }, "F3 0F 58 47 74 0F 2F 05 ? ? ? ? F3 0F 11 47 74 72 0F 0F 57 C0" };

    ProjectileSpeed::ProjectileSpeed(foundry::HookGroup& hooks, const ProjectileTable& projectiles, bool sniperClock) :
        table(projectiles)
    {
        hooks.HookInstruction(Sites[Site::LaunchSpeed].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            if (const ProjectileTable::Projectile* projectile = Find(bjit::guest::Load<std::uint32_t>(cpu.GetRegister(Register::EBP) + FireModeArgument)))
            {
                cpu.GetXMM(0).F32[0] = projectile->Speed;
            }
        });
        hooks.HookInstruction(Sites[Site::ImpactDelay].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const bjit::guest::Address frame = cpu.GetRegister(Register::EBP);
            if (const ProjectileTable::Projectile* projectile = Find(bjit::guest::Load<std::uint32_t>(frame + FireModeArgument)))
            {
                cpu.GetXMM(0).F32[0] = bjit::guest::Load<float>(frame + DistanceArgument) / projectile->Speed;
            }
        });
        constexpr auto Rifle = *black::ResourceKey::Encode("BG1_SNR");
        const auto* round = table.Find(Rifle);
        if (!sniperClock || !round)
            return;
        hooks.HookInstruction(SniperClock.Address, [speed = round->Speed](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<const black::SnipingBehaviour> sniper(cpu.GetRegister(Register::EDI));
            const auto* brain = sniper ? sniper->Common.Brain.Get() : nullptr;
            const auto* body = brain ? brain->Body.Get() : nullptr;
            const auto* weapon = body ? body->Carried.Weapon.Get() : nullptr;
            if (weapon && weapon->Definition && weapon->Definition->Name == Rifle)
            {
                auto& delta = cpu.GetXMM(0).F32[0];
                delta = SniperShot::FlightStep(body->Position, sniper->Common.Aim, speed, delta);
            }
        });
    }

    const ProjectileTable::Projectile* ProjectileSpeed::Find(bjit::guest::Address mode) const noexcept
    {
        const foundry::GPointer<const black::FireMode> fired(mode);
        const foundry::GPointer<const black::WeaponInstance> weapon = fired ? fired->Weapon : nullptr;
        if (!weapon || !weapon->Definition)
        {
            return nullptr;
        }
        const ProjectileTable::Projectile* const projectile = table.Find(weapon->Definition->Name);
        if (projectile && !projectile->Logged.test_and_set(std::memory_order_relaxed))
        {
            foundry::Logger::Info("ballistics: {} speed {} m/s", projectile->Weapon, projectile->Speed);
        }
        return projectile;
    }
}
