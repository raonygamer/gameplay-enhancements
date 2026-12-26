#include <gameplay/AirAbsorption.hpp>
#include <gameplay/FireCycle.hpp>
#include <gameplay/InsaneCombat.hpp>
#include <gameplay/InsaneMenu.hpp>
#include <gameplay/InsaneProgress.hpp>
#include <gameplay/InsaneRun.hpp>
#include <gameplay/IronSights.hpp>
#include <gameplay/Lean.hpp>
#include <gameplay/MuzzleFlash.hpp>
#include <gameplay/ProgressSave.hpp>
#include <gameplay/ProjectileSpeed.hpp>
#include <gameplay/ProjectileTable.hpp>
#include <gameplay/SightMesh.hpp>
#include <gameplay/SoundTravel.hpp>
#include <gameplay/SupersonicCrack.hpp>
#include <gameplay/ThirdSlot.hpp>
#include <gameplay/WeaponMotion.hpp>
#include <gameplay/WeaponRewards.hpp>
#include <gameplay/WeaponSettings.hpp>
#include <gameplay/multiplayer/CampaignRules.hpp>
#include <multiplayer/Reserves.hpp>

#include <multiplayer/Mission.hpp>

#include <foundry/I18n.hpp>
#include <foundry/Logger.hpp>
#include <foundry/Mod.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/AI.hpp>
#include <foundry/black/Camera.hpp>
#include <foundry/black/Character.hpp>
#include <foundry/black/Display.hpp>
#include <foundry/black/Equipment.hpp>
#include <foundry/black/FrontEnd.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/Inventory.hpp>
#include <foundry/black/Profile.hpp>
#include <foundry/black/ResourceKey.hpp>
#include <foundry/black/Sound.hpp>
#include <foundry/black/Weapon.hpp>
#include <foundry/fixes/FrameClock.hpp>
#include <foundry/game/CodeSearch.hpp>
#include <foundry/game/CodeSite.hpp>
#include <foundry/mods/ModVersion.hpp>
#include <foundry/ui/options/OptionCatalog.hpp>
#include <foundry/ui/options/SharedPages.hpp>

#include <bjit/hook/Manager.hpp>

#include <runner/render/Renderer.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace gameplay
{
    namespace
    {
        /// Where the mod's translations are in its folder.
        constexpr std::string_view Translations = "assets/translations/menu.json";

        /// INSANE: its progress, its file, its run, its pages and its fighting.
        struct Insane
        {
            /// Installs INSANE's hooks and subscriptions; the caller verified their sites.
            ///
            /// @param context Borrowed bFoundry configuration and hooks.
            explicit Insane(foundry::ModContext& context) :
                progress(context.Hooks),
                save(context.Hooks, progress),
                run(context.Hooks, progress),
                menu(progress, run)
            {
            }

            InsaneProgress progress; ///< Live and saved INSANE missions.
            ProgressSave save;       ///< The progress file beside the profile save's.
            InsaneRun run;           ///< Missions played on INSANE.
            InsaneMenu menu;         ///< INSANE on the front end's pages.
            /// How INSANE fights, where its code matches; without it, INSANE fights as Black Ops.
            std::optional<InsaneCombat> combat;
            /// The player's third weapon, where its code matches; without it, INSANE has Black Ops' two.
            std::optional<ThirdSlot> slot;
        };

        /// @param code Search over the loaded title image.
        /// @return Whether INSANE's game symbols and every instruction it hooks are where Gameplay+ expects them.
        bool IsInsaneSupported(const foundry::game::CodeSearch& code)
        {
            if (!black::CampaignProgress::Live || !black::Completion::Weights || !black::Completion::RankScale || !black::Game::Current || !black::Mission::Levels || !black::ProfileManager::Current || !black::ProfileManager::Sign ||
                !black::ProfileManager::Verify)
            {
                foundry::Logger::Error("insane: game symbols unresolved");
                return false;
            }
            return foundry::game::Present(code, "insane progress", InsaneProgress::Sites) && foundry::game::Present(code, "insane file", ProgressSave::Sites) &&
                   foundry::game::Present(code, "insane run", InsaneRun::Sites);
        }

        /// @param code Search over the loaded title image.
        /// @return Whether the weapons, the health packs, the camera and every instruction INSANE's fighting hooks
        ///         are where Gameplay+ expects them.
        bool IsInsaneCombatSupported(const foundry::game::CodeSearch& code)
        {
            if (!black::WeaponDatabase::Current || !black::Character::UseHealthPack || !black::Display::Current || !black::Camera::Current)
            {
                foundry::Logger::Error("insane combat: game symbols unresolved");
                return false;
            }
            return foundry::game::Present(code, "insane combat", InsaneCombat::Sites);
        }

        /// @param code Search over the loaded title image.
        /// @return Whether the player's inventory, its loadout, the weapons' making and every instruction the third
        ///         slot hooks are where Gameplay+ expects them.
        bool IsThirdSlotSupported(const foundry::game::CodeSearch& code)
        {
            if (!black::Character::SetUpPlayer || !black::Inventory::SetSlots || !black::Inventory::CanTake || !black::Inventory::Take || !black::Loadout::Save || !black::Loadout::SetDefault || !black::WeaponDatabase::Current ||
                !black::WeaponDatabase::Find || !black::WeaponDatabase::Create || !black::WeaponInstance::SetRounds || !black::World::Current)
            {
                foundry::Logger::Error("third slot: game symbols unresolved");
                return false;
            }
            return foundry::game::Present(code, "third slot", ThirdSlot::Sites);
        }

        /// @return Whether the sounds that travel, the hearing, the brains' thoughts, the level's clock and the
        ///         camera are where Gameplay+ expects them.
        bool IsSoundTravelSupported()
        {
            if (!black::WeaponSound::Fire || !black::WeaponSound::Update || !black::ImpactSound::Queue || !black::ImpactSound::Resolve || !black::ImpactSound::Play || !black::ExplosionSound::Announce || !black::ExplosionSound::Request ||
                !black::ExplosionSound::Start || !black::ExplosionSound::Schedule || !black::ExplosionSound::Bass || !black::Hearing::Register || !black::AIBrain::Think || !black::World::Current || !black::Camera::Current)
            {
                foundry::Logger::Error("sound travel: game symbols unresolved");
                return false;
            }
            return true;
        }

        /// @param code Search over the loaded title image.
        /// @return Whether the shots, their tracing, the bullet-bys, the pass-by player, the sound memory and
        ///         the camera are where Gameplay+ expects them.
        bool IsSupersonicCrackSupported(const foundry::game::CodeSearch& code)
        {
            if (!black::FireMode::Fire || !black::PassBySound::BulletBy || !black::PassBySound::FrontGain || !black::PassBySound::LFEGain || !black::PassBySound::SurroundGain || !black::PassBySound::OverridePan ||
                !black::SoundChannelPool::Acquire || !black::SoundChannel::Play || !black::SoundChannel::SetSpeakerGains || !black::PlayRequest::Defaults || !black::SoundSample::Table ||
                !black::WaveFormat::PCM || !black::Wave::Create || !black::Wave::Destroy || !black::WavePlacement::Preset || !black::WavePlacement::Location || !black::WavePlacement::Size || !black::SoundArena::Allocate ||
                !black::SoundOutput::Configure || !black::SoundSystem::Current || !black::World::Current || !black::Camera::Current)
            {
                foundry::Logger::Error("crack: game symbols unresolved");
                return false;
            }
            return foundry::game::Present(code, "supersonic crack", SupersonicCrack::Sites);
        }

        /// @param runner Host providing DirectSound and its release version.
        /// @param code Search over the loaded title image.
        /// @return Whether this host and title can play reports outside console RAM.
        /// @note Earlier banks consume the pages needed to reopen the menu video on mission exit.
        bool IsMuzzlePlaybackSupported(const runner::Context& runner, const foundry::game::CodeSearch& code)
        {
            using foundry::mods::ModVersion;
            const auto version = ModVersion::Parse(runner.RunnerVersion);
            if (!runner.DirectSound || !version || *version < ModVersion{ 1, 0, 452, {} })
            {
                foundry::Logger::Warn("muzzle: separate sample banks unavailable, requires bRunner 1.0.452");
                return false;
            }
            return foundry::game::Present(code, "muzzle playback", MuzzlePlayback::Sites);
        }

        /// A mod lifetime owns each feature whose game code is where Gameplay+ expects it, each on its own.
        class Gameplay
        {
        public:
            /// Installs each feature the game supports.
            ///
            /// @param context Borrowed bFoundry configuration and hooks.
            /// @param code Search over the loaded title image.
            /// @param service Required campaign networking API.
            Gameplay(foundry::ModContext& context, const foundry::game::CodeSearch& code, multiplayer::API& service) :
                texts(foundry::GetRuntime().GetTexts().Attach(context.ID, context.Directory)),
                controls(context),
                rules(service)
            {
                if (!texts || !texts->Asset(Translations))
                {
                    foundry::Logger::Warn("gameplay: translations unavailable");
                }
                if (black::ModelBundle::Relocate)
                {
                    context.Hooks.HookFunction(black::ModelBundle::Relocate, [](auto& original, foundry::GPointer<black::ModelBundle> bundle)
                    {
                        // In guns.bin the texture section immediately follows
                        // geometry. The title replaces both offsets in place.
                        if (bundle)
                        {
                            const auto start = bundle->Geometry.GetAddress();
                            const auto end = bundle->Textures.GetAddress();
                            if (start >= sizeof(black::ModelBundle) && end > start && end <= 4 * 1024 * 1024)
                            {
                                auto* bytes = reinterpret_cast<std::byte*>(bundle.Get());
                                const auto changed = SightMesh::OpenWorld({ bytes + start, end - start });
                                if (!changed.empty())
                                    bjit::guest::WriteMarks::Note(bjit::guest::ToAddress(changed.data()), static_cast<std::uint32_t>(changed.size()));
                            }
                        }
                        original(bundle);
                    });
                }
                if (auto read = ProjectileTable::Read(context.Directory / ProjectileTable::Asset))
                {
                    table.emplace(std::move(*read));
                    if (const auto profiles = table->LoadMuzzles(context.Directory / ProjectileTable::MuzzleAsset); !profiles)
                    {
                        foundry::Logger::Warn("muzzle audio: {} unavailable: {}", ProjectileTable::MuzzleAsset, profiles.error());
                    }
                }
                else
                {
                    foundry::Logger::Error("ballistics: {} unusable: {}", ProjectileTable::Asset, read.error());
                }
                if (context.Runner.Direct3D && context.Runner.Renderer && context.Runner.Renderer->GetCapabilities().Backend != runner::render::BackendKind::Null &&
                    foundry::game::Present(code, "player shot", std::span(&MuzzleFlash::Start, 1)) &&
                    foundry::game::Present(code, "first-person flash", MuzzleFlash::Sites))
                {
                    // Earlier runners reserve their only recording observer for scene lighting.
                    using foundry::mods::ModVersion;
                    const auto version = ModVersion::Parse(context.Runner.RunnerVersion);
                    const bool actors = context.Runner.GPU && version && *version >= ModVersion{ 1, 0, 456, {} } &&
                                        foundry::game::Present(code, "actor flash", MuzzleFlash::ActorSites);
                    flash.emplace(context, actors);
                    ObserveWeapon(context, code);
                }
                if (black::Camera::Current && black::Display::Current && black::World::Current && black::WorldHit::Trace &&
                    foundry::GetRuntime().GetFeatures().GetControls() && foundry::game::Present(code, "lean", Lean::Sites))
                {
                    lean.emplace(context);
                }
                if (IsInsaneSupported(code))
                {
                    insane.emplace(context);
                    if (IsInsaneCombatSupported(code))
                    {
                        insane->combat.emplace(context.Hooks, insane->run);
                    }
                    if (IsThirdSlotSupported(code))
                    {
                        insane->slot.emplace(context.Hooks, insane->run);
                    }
                }
                if (black::World::Current && black::Game::Current && black::CampaignProgress::Live && foundry::game::Present(code, "weapon rewards", WeaponRewards::Sites))
                {
                    rewards.emplace(context.Hooks, controls, insane ? &insane->run : nullptr, flash ? flash->GetMaterials() : nullptr, rules);
                    ObserveFiring(context, code);
                    joining = foundry::GetRuntime().GetEvents().Subscribe<multiplayer::MissionJoining>([this](multiplayer::MissionJoining& event)
                    {
                        if (!rules.Prepare(event.Host, event.Final))
                            event.Defer = true;
                    });
                }
                if (table && foundry::game::Present(code, "projectile speeds", ProjectileSpeed::Sites))
                {
                    projectiles.emplace(context.Hooks, *table, foundry::game::Present(code, "sniper flight", std::span(&ProjectileSpeed::SniperClock, 1)));
                }
                if (IsSoundTravelSupported())
                {
                    sound.emplace(context.Hooks);
                }
                if (context.Runner.Mixer && foundry::game::Present(code, "air absorption", AirAbsorption::Sites))
                {
                    air.emplace(context.Hooks, *context.Runner.Mixer, Air{});
                }
                if (table && IsSupersonicCrackSupported(code))
                {
                    crack.emplace(context, *table, Air{}, IsMuzzlePlaybackSupported(context.Runner, code), controls);
                }
            }

            /// Shares mission rules without changing the local settings file.
            void UpdateSession()
            {
                if (!rewards)
                    return;
                if (!lastRule && !rules.IsActive())
                {
                    rewards->ApplyAmmo();
                    return;
                }
                const auto policy = rules.Update(insane && insane->run.IsActive(), rewards->HasLocalInfiniteAmmo(), rewards->HasPlayerGold());
                if (policy != lastRule)
                {
                    rewards->SetSessionAmmo(policy);
                    lastRule = policy;
                    if (policy)
                        foundry::Logger::Info("gameplay: host infinite ammo {}", *policy);
                    else
                        foundry::Logger::Info("gameplay: local ammo rules restored");
                }
                rewards->ApplyAmmo();
            }

            /// @return Whether any feature is installed.
            bool IsActive() const noexcept
            {
                return rewards.has_value() || lean.has_value() || insane.has_value() || projectiles.has_value() || sound.has_value() || air.has_value() || crack.has_value() || flash.has_value();
            }

        private:
            /// @param context Hooks for the lifetime of this mod.
            /// @param code Search for the active animation sampler.
            void ObserveFiring(foundry::ModContext& context, const foundry::game::CodeSearch& code)
            {
                // USA 0x180279 pushes the delta, then the palette. At the
                // call only the sampler's copy of the delta should change.
                constexpr foundry::game::CodeSite Sample[] = { { { 0x0018027B }, "E8 ? ? ? ? 83 C4 08 57 8B C6 88 9E B7 00 00 00 E8 ? ? ? ? 8B" } };
                if (!foundry::game::Present(code, "firing cycle", Sample))
                    return;
                context.Hooks.HookInstruction(Sample[0].Address, [this](bjit::hook::InstructionContext& cpu)
                {
                    using bjit::guest::Register;
                    const auto* world = black::World::Get();
                    if (!world || !world->Local.Rig || world->Local.Rig.GetAddress() != cpu.GetRegister(Register::ESI))
                        return;
                    const auto rig = world->Local.Rig;
                    const auto weapon = world->Local.Carried.Weapon;
                    if (!weapon || !weapon->Primary || !weapon->Primary->Data || !rig->Palette || !rig.As<black::AnimationController>()->IsFiring())
                    {
                        cycle = {};
                        return;
                    }
                    const float rate = rewards->FireRate(*weapon);
                    const foundry::GPointer<float> delta(cpu.GetRegister(Register::ESP) + 4);
                    cycle.Advance(weapon.GetAddress(), weapon->Definition ? weapon->Definition->Name : 0, weapon->Primary->Rounds, weapon->Primary->Data->ShotInterval, rate, *rig->Palette, *delta);
                });
            }

            /// @param context Mod hooks for the duration of title execution.
            /// @param code Search for the player-only attachment transform.
            void ObserveWeapon(foundry::ModContext& context, const foundry::game::CodeSearch& code)
            {
                // EDI points to the player's weapon transform, rebuilt from identity
                // at 0x1E632C. Apply once after sway, before the attachments (0x17F0F0)
                // and the rendered mesh (0x1D265D) take separate copies.
                constexpr foundry::game::CodeSite Pose[] = { { { 0x001E6757 }, "8B 8B 28 03 00 00 51 E8 ? ? ? ? 5F 5E 5B 8B E5 5D C2 04 00" } };
                const bool supported = black::World::Current && foundry::game::Present(code, "weapon motion", Pose);
                context.Hooks.HookInstruction(MuzzleFlash::Start.Address, [this, supported](bjit::hook::InstructionContext&)
                {
                    const auto seed = flash->Fire();
                    if (!supported)
                        return;
                    const auto* world = black::World::Get();
                    if (world && world->Local.Carried.Weapon)
                    {
                        const auto weapon = world->Local.Carried.Weapon;
                        const float strength = float(controls.Page.Value(WeaponSettings::Motion)) * .01f;
                        const float rate = rewards ? rewards->FireRate(*weapon) : 1.f;
                        sights.Fire(world->Timer.Time, weapon.GetAddress(), seed, strength, rate);
                        motion.Fire(world->Timer.Time, weapon.GetAddress(), seed, weapon->Aiming ? .35f * strength : strength, rate);
                    }
                });
                if (!supported)
                    return;
                const auto& camera = foundry::ui::options::pages::Camera;
                const auto page = foundry::GetRuntime().GetOptions().Page(camera.ID, std::string(camera.Title), camera.Order);
                page->Add(controls.Page.MakeRow(WeaponSettings::Motion), 800);
                page->Add(controls.Page.MakeRow(WeaponSettings::Sights), 810);
                ObserveSightMeshes(context, code);
                ObserveAimTransitions(context, code);
                ObserveEjection(context, code);
                // The reticle update blends two layers. XMM0 holds each layer's
                // final opacity just before the store at 0x139F2E. BLACK already
                // writes zero on the other path and rebuilds both on every update.
                constexpr foundry::game::CodeSite Opacity[] = { { { 0x00139F2E }, "F3 0F 11 84 24 9C 00 00 00 8B 02 0F 28 84 24 90 00 00 00 0F 29 40 10" } };
                if (foundry::game::Present(code, "iron sight reticle", Opacity))
                    context.Hooks.HookInstruction(Opacity[0].Address, [this](bjit::hook::InstructionContext& cpu)
                    {
                        if (sights.IsAiming())
                            cpu.GetXMM(0).F32[0] = 0.f;
                    });
                context.Hooks.HookInstruction(Pose[0].Address, [this](bjit::hook::InstructionContext& cpu)
                {
                    const auto* world = black::World::Get();
                    if (!world || !world->Local.Carried.Weapon)
                    {
                        sights.Reset();
                        motion = {};
                        return;
                    }
                    const auto& local = world->Local;
                    const auto weapon = local.Carried.Weapon;
                    const foundry::GPointer<black::MuzzleTransform> root(cpu.GetRegister(bjit::guest::Register::EDI));
                    if (motion.Active())
                        motion.Apply(world->Timer.Time, weapon.GetAddress(), *root);
                    if (!weapon->Optics || (!(local.Carried.Zoom > 1.f) && weapon->Optics->Zoom != 1.f) ||
                        !controls.Page.IsEnabled(WeaponSettings::Sights) || !weapon->Definition || !local.Rig || !local.Rig->Muzzle)
                    {
                        sights.Reset();
                        return;
                    }
                    const float target = IronSights::Zoom(weapon->Definition->Name, weapon->Optics->Zoom);
                    if (!(target > 1.f) || (SightMesh::IsP90(weapon->Definition->Name) && !mounted.load(std::memory_order_relaxed)))
                    {
                        sights.Reset();
                        return;
                    }
                    const float zoom = (local.Carried.Zoom - 1.f) / (target - 1.f);
                    const float strength = float(controls.Page.Value(WeaponSettings::Motion)) * .01f;
                    sights.Apply(world->Timer.Time, weapon.GetAddress(), weapon->Definition->Name, weapon->Aiming, zoom, local.Rig->Muzzle->Local, *root, weapon->Suppressed, local.Position, strength, local.FireRequest);
                });
            }

            /// Aligns the case once, before BLACK computes its launch velocity.
            /// @param context Hooks for the lifetime of the mod.
            /// @param code Search for the case pool insertion.
            /// @note USA 0x162FEC reads the character at EBP+8. At 0x163035 BLACK has copied the
            ///       local port from the rig to ESP+0x60 and kept its forward axis in XMM6.
            ///       The animation event precedes the next weapon pose update at 0x1E6757.
            void ObserveEjection(foundry::ModContext& context, const foundry::game::CodeSearch& code)
            {
                constexpr foundry::game::CodeSite Ejection[] = { { { 0x00163035 }, "33 DB 8D 41 30 8D 9B 00 00 00 00 83 38 00 74 14 43 05 80 00 00 00 83 FB 0E" } };
                if (!foundry::game::Present(code, "case ejection", Ejection))
                    return;
                context.Hooks.HookInstruction(Ejection[0].Address, [this](bjit::hook::InstructionContext& cpu)
                {
                    using bjit::guest::Register;
                    const auto* world = black::World::Get();
                    const foundry::GPointer<const foundry::GPointer<black::Character>> character(cpu.GetRegister(Register::EBP) + 8);
                    if (!world || character->Get() != &world->Local)
                        return;
                    const auto weapon = world->Local.Carried.Weapon;
                    const foundry::GPointer<black::MuzzleTransform> port(cpu.GetRegister(Register::ESP) + 0x60);
                    if (!weapon || !weapon->Definition || !sights.Eject(world->Timer.Time, weapon.GetAddress(), weapon->Definition->Name, *port))
                        return;
                    for (unsigned i = 0; i < 3; ++i)
                        cpu.GetXMM(6).F32[i] = port->Forward[i];
                });
            }

            /// @param context Hooks for the lifetime of the mod.
            /// @param code Search for the two zoom decisions and the idle animation selector.
            void ObserveAimTransitions(foundry::ModContext& context, const foundry::game::CodeSearch& code)
            {
                // BLACK drops aim when the requested zoom is unity. Let it
                // release the weapon naturally during a reload, even when the
                // aim button went down on the last tick of a firing action.
                constexpr foundry::game::CodeSite Sites[] = {
                    { { 0x001BB143 }, "0F 2E D1 9F F6 C4 44 0F 8B 12 01 00 00 8A 99 07 01 00 00 84 DB" },
                    { { 0x001BB258 }, "F3 0F 10 92 B4 00 00 00 EB DC 0F 2F C1 C6 81 05 01 00 00 00" },
                    { { 0x0017B8F5 }, "84 DB 5B 74 34 8B 92 F4 00 00 00 66 83 7A 18 00 68 ? ? ? ?" }
                };
                if (!foundry::game::Present(code, "weapon aim", Sites))
                    return;
                // The shotgun banks have no aimed idle (S_190/S_191).
                // A failed lookup leaves the last firing clip looping. Select
                // S_001/S_171 here instead. The following pop restores EBX.
                context.Hooks.HookInstruction(Sites[2].Address, [this](bjit::hook::InstructionContext& cpu)
                {
                    using bjit::guest::Register;
                    auto& saved = cpu.GetRegister(Register::EBX);
                    if (!(saved & 255u))
                        return;
                    const auto* world = black::World::Get();
                    if (!world)
                        return;
                    const auto weapon = world->Local.Carried.Weapon;
                    if (weapon && weapon.GetAddress() == cpu.GetRegister(Register::EDX) && weapon->Definition &&
                        IronSights::Zoom(weapon->Definition->Name, 1.f) > 1.f && controls.Page.IsEnabled(WeaponSettings::Sights))
                        saved &= ~255u;
                });
                const auto zoom = [this](bjit::hook::InstructionContext& cpu, bool advance)
                {
                    const auto* world = black::World::Get();
                    if (!world)
                        return;
                    const auto weapon = world->Local.Carried.Weapon;
                    if (!weapon || weapon.GetAddress() != cpu.GetRegister(bjit::guest::Register::ECX) ||
                        !weapon->Optics || weapon->Optics->Scoped ||
                        !weapon->Definition || !controls.Page.IsEnabled(WeaponSettings::Sights))
                        return;
                    const float original = weapon->Optics->Zoom;
                    const float target = IronSights::Zoom(weapon->Definition->Name, original, world->Local.FireRequest);
                    if (!advance)
                    {
                        if (target != original)
                            cpu.GetXMM(2).F32[0] = target;
                        return;
                    }
                    if (original != 1.f || target == 1.f)
                        return;
                    // The original reload of 1x now takes the "already at zoom"
                    // branch. Supply one capped step before bFoundry scales it
                    // by frame time, including frames longer than a retail tick.
                    auto& current = cpu.GetXMM(0).F32[0];
                    if (current >= 1.f && current < target)
                    {
                        const float share = foundry::fixes::FrameClock::GetShare();
                        const float limit = share > 1.f ? current * std::pow(target / current, 1.f / share) : target;
                        current = std::min(limit, current * (1.f + std::min(.025f, weapon->Optics->Rate)));
                    }
                };
                context.Hooks.HookInstruction(Sites[0].Address, [zoom](auto& cpu)
                {
                    zoom(cpu, false);
                });
                context.Hooks.HookInstruction(Sites[1].Address, [zoom](auto& cpu)
                {
                    zoom(cpu, true);
                });
            }

            /// Refines the sights once as BLACK loads a supported first-person weapon.
            /// @param context Mod hooks for the duration of title execution.
            /// @param code Search bound to the running title.
            /// @note At 0x1FBB5E ESI holds the completed single read's byte count.
            /// The callback at 0x1D1C30 relocates the file in EBP's job afterwards.
            void ObserveSightMeshes(foundry::ModContext& context, const foundry::game::CodeSearch& code)
            {
                constexpr foundry::game::CodeSite Stream[] = { { { 0x001FBB5E }, "89 B5 24 01 00 00 8B 85 10 01 00 00 85 C0 74 0D 8B 8D 14 01 00 00 51 55 FF D0" } };
                if (!foundry::game::Present(code, "first-person sights", Stream))
                    return;
                context.Hooks.HookInstruction(Stream[0].Address, [this](bjit::hook::InstructionContext& cpu)
                {
                    using bjit::guest::Register;
                    const auto size = cpu.GetRegister(Register::ESI);
                    if (!SightMesh::MatchesSize(size))
                        return;
                    const foundry::GPointer<const black::StreamJob> job(cpu.GetRegister(Register::EBP));
                    if (!job || !job->Buffer)
                        return;
                    std::uint64_t key;
                    std::memcpy(&key, job->Buffer.Get() + 16, sizeof(key));
                    const bool ring = SightMesh::IsP90(key);
                    std::span<std::byte> changed;
                    if (controls.Page.IsEnabled(WeaponSettings::Sights) && (!ring || flash->HasRingSight()))
                        changed = SightMesh::Open({ job->Buffer.Get(), size });
                    if (ring)
                        mounted.store(!changed.empty(), std::memory_order_relaxed);
                    if (!changed.empty())
                        bjit::guest::WriteMarks::Note(bjit::guest::ToAddress(changed.data()), static_cast<std::uint32_t>(changed.size()));
                });
            }

            std::unique_ptr<foundry::I18n::Source> texts;    ///< The mod's translations.
            std::optional<Lean> lean;                        ///< Manual peeking using the shared first-person view.
            WeaponSettings controls;                         ///< Shared by all weapon options.
            std::atomic<bool> mounted = false;               ///< Verified P90 models from the streaming thread.
            IronSights sights;                               ///< Local attachment reference while aiming.
            FireCycle cycle;                                 ///< Phase of the active first-person firing animation.
            WeaponMotion motion;                             ///< First-person animation only.
            std::optional<ProjectileTable> table;            ///< The weapons' speeds and calibres, where the table reads.
            std::optional<MuzzleFlash> flash;                ///< Weapon flashes where the renderer and draw sites are available.
            std::optional<Insane> insane;                    ///< INSANE, where its code matches.
            network::CampaignRules rules;                    ///< Policies scoped to matching host missions.
            foundry::events::EventBus::Subscription joining; ///< Captures the host decisions before the title loads.
            std::optional<bool> lastRule;                    ///< Previously applied host override.
            std::optional<WeaponRewards> rewards;            ///< Independent weapon finish and reserve choices.
            std::optional<ProjectileSpeed> projectiles;      ///< Projectile speeds, where their code matches and the table reads.
            std::optional<SoundTravel> sound;                ///< Sounds heard once they travelled, where their code matches.
            std::optional<AirAbsorption> air;                ///< The air's absorption of placed voices, where their code matches.
            std::optional<SupersonicCrack> crack;            ///< Supersonic cracks, where their code matches and the table reads.
        };

        /// Exists between the loader's Start and Stop callbacks.
        std::unique_ptr<Gameplay> Active;

        /// @param context Loader-owned services.
        /// @return Whether the module started with at least one feature.
        bool Start(foundry::ModContext& context)
        {
            if (context.Runner.Version != runner::Context::CurrentVersion || !context.Runner.Machine || Active)
            {
                return false;
            }
            foundry::Mod::Initialize(context);
            try
            {
                auto* service = MultiplayerQueryAPI(multiplayer::ABIVersion);
                if (!service)
                {
                    foundry::Logger::Error("gameplay: incompatible bMultiplayer API");
                    return false;
                }
                auto gameplay = std::make_unique<Gameplay>(context, foundry::game::CodeSearch(*context.Runner.Machine), *service);
                if (!gameplay->IsActive())
                {
                    return false;
                }
                if (!foundry::GetRuntime().GetFrameEnd().Add("gameplay multiplayer", []
                {
                    if (Active)
                        Active->UpdateSession();
                }))
                    return false;
                Active = std::move(gameplay);
                return true;
            }
            catch (const std::exception& error)
            {
                foundry::Logger::Error("Startup failed: {}", error.what());
                return false;
            }
        }

        /// Ends the subscriptions; the hooks go with the mod's hook group.
        void Stop()
        {
            MultiplayerSetReserveDefaults(multiplayer::RuleMode::Campaign, multiplayer::RuleMode::Campaign);
            Active.reset();
        }
    }
}

/// @param version bFoundry mod ABI requested by the loader.
/// @return This library's callback table, or null for an incompatible loader.
FOUNDRY_EXPORT const foundry::ModModule* FoundryQueryMod(std::uint32_t version)
{
    static constexpr foundry::ModModule Module = { foundry::ModABIVersion, sizeof(foundry::ModModule), &gameplay::Start, &gameplay::Stop };
    return version == Module.Version ? &Module : nullptr;
}
