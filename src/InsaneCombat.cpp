#include <gameplay/InsaneCombat.hpp>

#include <gameplay/SniperShot.hpp>
#include <gameplay/network/CampaignRules.hpp>

#include <foundry/Logger.hpp>
#include <foundry/black/AI.hpp>
#include <foundry/black/Camera.hpp>
#include <foundry/black/Character.hpp>
#include <foundry/black/Collision.hpp>
#include <foundry/black/Display.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/ResourceKey.hpp>
#include <foundry/black/Weapon.hpp>

#include <bjit/hook/Manager.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <tuple>

namespace gameplay
{
    namespace
    {
        using bjit::guest::Register;

        /// Sites, by what each is.
        enum Site : std::size_t
        {
            SquadHit,     ///< Damage after falloff, before immediate and accumulated hits diverge.
            BulletHit,    ///< The player's bullet handler past reading the shooter into ESI, the hit at EBP + 8.
            BulletDamage, ///< Where the handler deals the hit's damage, past the shooter's blank gate.
            Spawn,        ///< The AI's spawn past giving the character in EAX its health.
            PackTake,     ///< TakeHealthPack taking the pack, the count in AL.
            PackRefuse,   ///< Where TakeHealthPack refuses the pack, as at a full pouch.
            Spread,       ///< The spread's scaling of the stray in EDI, the fire mode in ESI.
            SniperAim,    ///< The sniping behaviour's aiming in ESI at the player in EDI.
            SniperAimed,  ///< Where the aiming goes on past storing its aim.
            Count,
        };

        /// Where the hit is in the player's bullet handler's frame: its arguments.
        constexpr std::uint32_t HitArgument = 0x8;
        /// Dispatch checks Type for a soldier at 0x1D89F0, and the soldier's group at 0x1D89F9.
        constexpr std::uint32_t Soldier = 1;
        /// The dispatcher's local at ESP + 8 holds this hit's damage (0x1D8AA8).
        constexpr std::uint32_t ImpactDamage = 0x8;
        /// BLACK's full health on Black Ops, the underlying difficulty of INSANE (0x13F10).
        constexpr float FullHealth = 750.f;
        /// The largest share of its spread a shot strays by on each of its two axes: the spread's random factor
        /// r² − ½, for r from 0 to 1 (0x1CF1F9).
        constexpr float AxisStray = 0.5f;
        /// The WA2000's name.
        constexpr std::uint64_t SniperRifle = *black::ResourceKey::Encode("BG1_SNR");

        /// @param point A point with a fourth component.
        /// @return The point's first three components.
        black::Vector3 ToVector3(const std::array<float, 4>& point) noexcept
        {
            return { point[0], point[1], point[2] };
        }

        /// @param character A character.
        /// @return Whether the character is a hostile AI, excluding players in borrowed models.
        bool IsEnemy(const black::Character& character) noexcept
        {
            const black::AIBrain* const brain = character.Brain.Get();
            const auto* world = black::World::Get();
            return character.Type != black::Character::Player && (!world || character.Group != world->Local.Group) &&
                   brain && brain->Type >= black::AIBrain::FirstEnemy;
        }

        /// @param weapon The firing weapon's number.
        /// @return Whether it identifies a WA2000.
        bool IsFromSniperRifle(std::int32_t weapon) noexcept
        {
            const black::WeaponDatabase* const database = black::WeaponDatabase::Get();
            if (!database || weapon < 0)
            {
                return false;
            }
            const black::WeaponDefinition* const definition = database->Definition(static_cast<std::uint32_t>(weapon));
            return definition && definition->Name == SniperRifle;
        }

        /// Changes just one hit, leaving the weapon definition and subsequent pellets alone.
        /// @param shooter Hostile that fired the shot.
        /// @param target Member of the player's squad.
        /// @param weapon The weapon number supplied by BLACK.
        /// @param damage Damage of this impact after falloff.
        /// @return Whether the shot qualifies for the sniper kill in the player's handler.
        bool ApplyEnemyHit(const black::Character& shooter, const black::Character& target, std::int32_t weapon, float& damage)
        {
            if (IsFromSniperRifle(weapon))
            {
                const auto from = ToVector3(shooter.Position);
                const auto at = ToVector3(target.Position);
                if (SniperShot::IsLethal(from, at))
                {
                    // A squad soldier's native health can be invulnerable. Only the local player
                    // stores their current campaign health in this object.
                    const float health = target.Type == black::Character::Player ? target.Health : FullHealth;
                    damage = std::max(damage, health);
                    foundry::Logger::Info("insane: sniper strike distance={:.1f} height={:.1f}", std::hypot(from[0] - at[0], from[1] - at[1], from[2] - at[2]), from[1] - at[1]);
                    return true;
                }
            }
            damage *= InsaneCombat::EnemyDamage;
            return false;
        }

        /// @param feet The player's feet.
        /// @param muzzle Where the sniper's shot leaves the rifle.
        /// @return The player's view while the display looks through the player's camera; otherwise a view that
        ///         takes in every way, looking from the player's head towards the sniper.
        SniperShot::View GetView(const black::Vector3& feet, const black::Vector3& muzzle) noexcept
        {
            const black::Display* const display = black::Display::Get();
            const black::Camera* const camera = black::Camera::Get();
            if (display && camera && camera->Active != 0 && display->Camera.Target.Get() == &camera->View)
            {
                if (const black::CameraFrame* const frame = display->Camera.GetFrame())
                {
                    return { frame->Local.Position.Direction, frame->Local.Forward.Direction, camera->FieldOfView * std::numbers::pi_v<float> / 360.f };
                }
            }
            const black::Vector3 head = { feet[0], feet[1] + SniperShot::BodyHeight, feet[2] };
            black::Vector3 toward = { muzzle[0] - head[0], muzzle[1] - head[1], muzzle[2] - head[2] };
            const float length = std::hypot(toward[0], toward[1], toward[2]);
            if (length > 0.f)
            {
                toward = { toward[0] / length, toward[1] / length, toward[2] / length };
            }
            return { head, toward, std::numbers::pi_v<float> };
        }

        /// @param shooter The character whose shot it is.
        /// @return The tangent of the widest angle the character's shot strays by on INSANE, from its weapon's
        ///         primary fire mode at its widest, or zero without one.
        float GetStray(const black::Character& shooter) noexcept
        {
            const black::WeaponInstance* const weapon = shooter.Carried.Weapon.Get();
            const black::FireMode* const mode = weapon ? weapon->Primary.Get() : nullptr;
            const black::FireModeData* const data = mode ? mode->Data.Get() : nullptr;
            if (!data)
            {
                return 0.f;
            }
            return std::numbers::sqrt2_v<float> * AxisStray * (data->Spread + data->HeatSpread) * weapon->SpreadScale * InsaneCombat::SpreadShare;
        }
    }

    /// @note The dispatcher (0x1D89E0) keeps the impact in ESI and the firing mode in EDI. It passes the same
    ///       damage to the victim at 0x1D8B31 or to the pellet list at 0x1D8B54. Squad members use the soldier
    ///       handler, so only their authority changes those impacts here. The local player keeps its own handler.
    ///       The player's bullet handler (0x1ED990, the player in EBX) reads the shooter into ESI and its brain at
    ///       0x1ED9E9, and deals the hit's damage from 0x1EDA02, past the brain's blank gate (0x1ED9F7): the player
    ///       dies where the damage is at least the health (0x1EDA86). The AI's spawn (0x1AF880) gives the character
    ///       in EAX its 100 health at 0x1AF98E, after the character's making (0x1DF440) set its team at 0x1DA753 and the
    ///       brain's type at 0x1D2254. TakeHealthPack takes the pack at 0x1EA6CD and refuses it from 0x1EA6BB, both past its push
    ///       of ESI. The spread's scaling (0x1CF260) multiplies the stray in EDI by the weapon's SpreadScale. The
    ///       sniping behaviour's aiming at the player (0x1A26A0) stores its aim at 0x1A27A5 and goes on at
    ///       0x1A27A9, the stack as at 0x1A26A0.
    constinit const std::array<foundry::game::CodeSite, 9> InsaneCombat::Sites = { {
        { { 0x001D8B00 }, "8A 44 24 20 84 C0 74 32 8B 47 04 8B 7C 24 24 8B 4E 24" },
        { { 0x001ED9E9 }, "8B 86 24 03 00 00 85 C0 0F 84 ? ? ? ? 8A 48 4D" },
        { { 0x001EDA02 }, "8D 86 A0 00 00 00 8B 08 8B 50 04 89" },
        { { 0x001AF996 }, "8B C6 5E 5B 8B E5 5D C2 30 00" },
        { { 0x001EA6CD }, "8B 35 ? ? ? ? FE C0 57 0F BE F8" },
        { { 0x001EA6BB }, "6A 01 6A 00 BE 35 00 00 00 E8" },
        { { 0x001CF260 }, "0F 28 0F F3 0F 11 44 24 0C 8D 4C 24" },
        { { 0x001A26A0 }, "0F 28 87 A0 00 00 00 68 8F C2 75 3D" },
        { { 0x001A27A9 }, "8B 7E 48 8B 87 EC 06 00 00 81 C7 60" },
    } };

    static_assert(Site::Count == std::tuple_size_v<decltype(InsaneCombat::Sites)>);

    InsaneCombat::InsaneCombat(foundry::HookGroup& hooks, const InsaneRun& insane, const network::CampaignRules& rules) :
        run(insane)
    {
        hooks.HookInstruction(Sites[SquadHit].Address, [this, &rules](bjit::hook::InstructionContext& cpu)
        {
            if (!run.IsActive() || !rules.IsHost())
            {
                return;
            }
            const foundry::GPointer<const black::WorldHit> impact(cpu.GetRegister(Register::ESI));
            const foundry::GPointer<const black::Character> target(impact->Entity.GetAddress());
            if (!target || target->Type != Soldier)
            {
                return;
            }
            const auto* world = black::World::Get();
            if (!world || target->Group != world->Local.Group)
            {
                return;
            }
            const foundry::GPointer<const black::FireMode> mode(cpu.GetRegister(Register::EDI));
            const auto* weapon = mode->Weapon.Get();
            if (weapon && weapon->Owner && IsEnemy(*weapon->Owner))
            {
                const foundry::GPointer<float> damage(cpu.GetRegister(Register::ESP) + ImpactDamage);
                ApplyEnemyHit(*weapon->Owner, *target, weapon->ID, *damage);
            }
        });
        hooks.HookInstruction(Sites[BulletHit].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            if (!run.IsActive())
            {
                return;
            }
            const foundry::GPointer<const black::Character> shooter(cpu.GetRegister(Register::ESI));
            const foundry::GPointer<const black::Character> player(cpu.GetRegister(Register::EBX));
            const foundry::GPointer<black::BulletHit> hit(cpu.GetRegister(Register::EBP) + HitArgument);
            if (!shooter || !player || !IsEnemy(*shooter))
            {
                return;
            }
            if (ApplyEnemyHit(*shooter, *player, hit->Weapon, hit->Damage))
            {
                cpu.ContinueAt(Sites[BulletDamage].Address);
            }
        });
        hooks.HookInstruction(Sites[Spawn].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<black::Character> character(cpu.GetRegister(Register::EAX));
            if (run.IsActive() && character && IsEnemy(*character))
            {
                character->Health *= EnemyHealth;
            }
        });
        hooks.HookInstruction(Sites[PackTake].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            if (run.IsActive() && static_cast<std::uint8_t>(cpu.GetRegister(Register::EAX)) >= HealthPackLimit)
            {
                cpu.ContinueAt(Sites[PackRefuse].Address);
            }
        });
        hooks.HookFunction(black::Character::UseHealthPack, [this](auto& original, foundry::GPointer<black::Character> character, std::uint32_t mode)
        {
            if (!run.IsActive() || !character || mode != black::Character::CarriedPack)
            {
                original(character, mode);
                return;
            }
            const float before = character->Health;
            original(character, mode);
            if (character->Health > before)
            {
                character->Health = before + (character->Health - before) * CarriedPackShare;
            }
        });
        hooks.HookInstruction(Sites[Spread].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            if (!run.IsActive())
            {
                return;
            }
            const foundry::GPointer<const black::FireMode> mode(cpu.GetRegister(Register::ESI));
            const black::WeaponInstance* const weapon = mode ? mode->Weapon.Get() : nullptr;
            const black::Character* const owner = weapon ? weapon->Owner.Get() : nullptr;
            if (!owner || (owner->Type != black::Character::Player && !IsEnemy(*owner)))
            {
                return;
            }
            black::Vector4& stray = *foundry::GPointer<black::Vector4>(cpu.GetRegister(Register::EDI));
            stray[0] *= SpreadShare;
            stray[1] *= SpreadShare;
        });
        hooks.HookInstruction(Sites[SniperAim].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            if (!run.IsActive())
            {
                return;
            }
            const foundry::GPointer<black::SnipingBehaviour> sniping(cpu.GetRegister(Register::ESI));
            const foundry::GPointer<const black::Character> player(cpu.GetRegister(Register::EDI));
            if (!sniping || !player || sniping->Shot != 0)
            {
                return;
            }
            const black::AIBrain* const brain = sniping->Common.Brain.Get();
            const black::Character* const shooter = brain ? brain->Body.Get() : nullptr;
            if (!shooter || !IsEnemy(*shooter))
            {
                return;
            }
            const black::Vector3 feet = ToVector3(player->Position);
            const black::Vector3 muzzle = { shooter->Position[0], shooter->Position[1] + SniperShot::MuzzleHeight, shooter->Position[2] };
            const black::Vector3 mark = SniperShot::FindMiss(muzzle, feet, GetView(feet, muzzle), GetStray(*shooter));
            sniping->Common.Aim = { mark[0], mark[1], mark[2], player->Position[3] };
            cpu.ContinueAt(Sites[SniperAimed].Address);
        });
    }
}
