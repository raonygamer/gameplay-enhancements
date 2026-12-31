# Gameplay+

Gameplay+ adds the **INSANE** difficulty to BLACK's campaign and counts it on the **Operator Profile**, fires each weapon's shots at its own projectile speed, synthesizes gunfire and supersonic bullet cracks, and models travel time and air absorption for sounds in the world.

## Campaign networking

Gameplay+ runs on its own with bFoundry. Solo play opens no sockets. To play co-op, enable [bMultiplayer](https://github.com/raonygamer/bMultiplayer/tree/dev#running) 0.3.46 or later on every machine for server-side kit handling. Match all mod versions across the room, including dedicated servers.

The host chooses the finish, weapon stats, M16A2 and default ammo rule. The finish and starting weapon apply when BLACK loads the mission. The ammo rule can change in play. An explicit server override takes precedence. Your local settings stay saved and take effect again when you leave.

On INSANE, each eligible player records the result separately from Black Ops. Players who have yet to unlock the mission can join for practice without earning a clear. The host applies INSANE damage to enemy hits on the squad before BLACK dispatches the impact. The server also runs BLACK’s health pack handler for each guest. The same INSANE hook reduces carried healing for every player and leaves small packs at full strength.

Hold **Shift** or the **right bumper** while moving forward to sprint. Aiming, crouching or using a weapon interrupts the sprint. The camera and weapon follow actual travel, so running into a wall stops the stride. Bind sprint and both lean directions under **Input**.

Hold **Q** or **E** while aiming to lean. With bMultiplayer 0.3.82 or later, the server checks cover and fires from the resulting eye position.

### Network interface

Gameplay+ discovers the unique `foundry:campaign` service through bFoundry. It uses the provider’s admission, membership and direct connection properties. The [packets](include/gameplay/network/Loadout.hpp) belong to Gameplay+. A guest sends a fresh `gameplay:request_loadout` ticket for each load. Only the admitted server can answer with `gameplay:loadout` for that ticket, level and difficulty. Both packets use the existing ordered TCP connection. The loader yields to BLACK while it waits. While admission settles, the guest retries an unanswered request twice per second. If the server does not answer within ten seconds, the guest starts with rewards disabled.

The [movement packet](include/gameplay/network/MovementInput.hpp) carries a load ticket, a sequence number, a lean direction and a sprint button. The server checks the stance, movement direction and hands before raising the speed limit. Changes go out immediately over UDP, with a refresh every 50 ms while held. A TCP-only provider uses its ordered connection. The server drops stale packets, releases silent controls after 200 ms and runs the same wall traces as the local camera. A deployment or a new load clears the previous pose.

### Live tests

On Linux, stage the unpacked mods with a [bMultiplayer test build](https://github.com/raonygamer/bMultiplayer/tree/dev#live-campaign-tests) compiled with `BMULTIPLAYER_BUILD_SCENARIOS=ON`. Only this optional live harness imports its test tools. The tests run on private displays with separate copies of the save.

Run `python3 -B tests/session.py --mods /path/to/staged/mods --case silver`. Use `--host-profiles` to give the host a different initial save.

| Case | Check |
| --- | --- |
| `solo`, `mismatch` | Start without a multiplayer mod, then separately verify rejection of mismatched mod lists. |
| `finite`, `silver`, `silver-finite`, `unlimited` | Compare all 17 definitions, the starting weapon, finish and independent ammo defaults, then leave the session. |
| `reserve-gap` | Interrupt the network feed and verify finite reloads and recovery. |
| `dedicated` | Join a headless server with a starting weapon override. |
| `lean`, `dedicated-lean` | Shoot from cover in both directions. Compare the guest eye to the native server bullet origin, first hit and return to centre. |
| `seats` | Join with two guests, replace one in the same mission and check the loadout on both connections. |
| `treatment` | Compare host and guest healing from the same wound, verify the other player is unaffected and attempt to exceed the one-kit limit by clearing only the guest's count. |
| `incoming` | Check a live patrol's starting health and AK hits against both operators on INSANE. |
| `encounters` | Cross the same INSANE approach twice. Check one Uzi defender on both machines, then move the guest ahead and verify that the next arrival is skipped once. |
| `tactics` | Check that an INSANE soldier changes firing angle against the guest and that both machines show the move. This fixture uses quarter damage to keep the exposed guest alive. |
| `insane` | Cycle three guns, drop and recover one, compare every magazine with the server and check both mission results. |
| `gold` | Join a host that has already earned Gold. |
| `campaign` | Trigger the last objective in all eight INSANE missions, compare both saves and restart with a fresh guest to check Gold. This skips combat and needs a first-slot profile with every INSANE mission open and Black Ops initially selected. Pass `--difficulty-focus normal` if your profile starts on Normal. |

## INSANE

INSANE appears on the difficulty page below **Black Ops**. A mission opens on INSANE once its Hard play has met the objective target, which fills Hard's completion mark. Black Ops' own unlocks do not apply.

INSANE keeps the Black Ops objectives and targets. These rules apply throughout the campaign.

- Enemies' bullets do 50 % more damage, and enemies enter the level with a third less health.
- You carry one health pack at most, and it heals a quarter of what it heals on Black Ops. The small packs that heal you as you pick them up heal as much as on Black Ops.
- You carry three weapons instead of two. The same button switches through the three in turn. With a slot free, picking up a weapon fills it; with all three full, it replaces the weapon in your hands, as on Black Ops. A checkpoint gives back all three. The game keeps two weapons' first-person models loaded, so a second switch right after the first waits until the third's has loaded.
- Your shots and the enemies' spread half as wide. The crosshair may still show the game's spread.
- A sniper's opening shot, its first, or its first after 10 s without firing, misses you so that you see it land: it is aimed at the ground 5 to 20 m ahead of you, inside your view where a mark there keeps the shot clear of you by as far as it may stray. Whatever lies on its way, a wall or a slope, stops it sooner.
- A WA2000 bullet fired from at least 50 m away and from above, its shooter's feet at least 1° up from yours, kills you outright, even from a burst the game fires to do no damage. Nothing else does more than its damage.

The difficulty page sums these up in INSANE's description.

Across the eight missions, [38 positions](docs/encounters.md) give individual defenders a view of the next corner, crossing or landing. Shotgunners guard the shorter approaches. Riflemen watch longer lanes. Each can arrive once, while still out of sight. If you or a teammate have already passed the position, the game skips that arrival.

In Veblensk City Street, the soldier in the upper window carries a WA2000. His rifle falls into the street. Four more soldiers join the original attackers at the museum breach. The armored soldier carries a Magnum and a breakable shield, the shotgunner carries a SPAS-12, and two riot shield soldiers carry MAC-10s. All four drop their guns.

It keeps its own results beside Black Ops'. Black Ops progress and rewards stay unchanged. Completing all eight INSANE missions unlocks Gold Bonuses across all difficulties. The mission information, results and briefing name the difficulty INSANE. Career totals such as play time and headshots count INSANE missions, as they count every other mission.

### How enemies react on INSANE

While one soldier fires, a nearby rifleman who has seen the same opponent can step sideways to open a second angle. A shotgunner or Uzi gunner can close the gap under rifle fire. A rifleman can step back and to one side to keep a clear line past them. A soldier taking a hit or running low on rounds can move behind the shooter. An intact shield facing the threat makes better cover. The soldier can then step out to fire again. BLACK checks the ground and clearance and controls each soldier’s walking and running speed.

Separate pairs can move at once when each has its own covering gun and their paths stay clear. A lone soldier can change firing positions after a sustained exchange. If recalled to the same post, the soldier tries a different angle next time. A soldier taking a hit or running short on ammunition looks for walls that screen the waist and both shoulders. Faster weapons need more rounds left to cover the same retreat.

Ordinary infantry ease into large turns. Their eyes lead their shoulders and feet. A noise behind them can make them turn, but they need to see the target again and steady their aim before firing. Scripted arrivals, formations and specialist attacks keep their orders.

When a nearby wall blocks their view or their gun, soldiers can lean around its edge for a brief look. They try a short lean first and reach farther only if the eye or weapon still lacks a clear lane. They need a fresh sighting and clear lines from both positions before firing.

Soldiers notice if you hold the same patch for three seconds, reappear twice from behind the same corner or cross the same stretch twice in one direction. A soldier who has seen you peek repeatedly can change angles for up to 1.8 seconds after losing sight of you. Breaking sight interrupts a crossing.

Other squads gain 25% confidence in a habit each time a soldier confirms it for that player, up to 100%. Several soldiers watching the same pass count it once. A new squad still has to see you stand still, emerge from cover or cross open ground before acting. Soldiers keep what they learned until the mission ends. Positions and directions stay with the observer and clear when the area changes.

In co-op the campaign server makes these decisions for the whole room. Each player has a separate history. When a server cannot identify a guest’s character, soldiers rely on their own observations of that character.

## Operator Profile

The completion counts each INSANE mission completed with Black Ops' share: 10 more shares on top of the game's 100. The percent shown is the shares earned out of 110, rounded down, so a profile at the game's 100% shows 90% until INSANE is done.

The rank stays the game's own. Once every mission of the game is complete, the rank reads **Black Ops** with a star. A second star follows once every INSANE mission is complete too, at 100%.

## Projectile Speeds

The game launches the player's bullets at its own speed, and delays other shots' distant hits as if every weapon fired at 144 m/s. Gameplay+ gives each weapon listed in `assets/projectiles.json` its own speed: its bullets travel at it, and its delayed hits wait their distance over it. Weapons the file leaves out keep the game's timing.

AI snipers use a separate timer between the WA2000 flash and the hit test. Gameplay+ advances it by the fraction of the shot’s distance covered each simulation step. At 940 m/s a 94 m shot takes about 100 ms, rounded to a simulation tick. This applies on every difficulty and leaves the time spent aiming before the flash alone.

The file maps each weapon's name in the game to its speed in metres per second, optionally its bullet's `diameter` and `length` in millimetres, both or neither. The optional `round` identifies the ammunition for muzzle audio. The optional `name` is for people reading the file.

```json
{
  "weapons": {
    "BG1_SNR": { "round": "300_mag", "name": "Walther WA2000, .300 Winchester Magnum", "speed": 940, "diameter": 7.82, "length": 35.6 }
  }
}
```

A weapon's name is up to 12 of `A`–`Z`, `0`–`9`, `_`, `-` and `/`, in either case, as the game keys it. The shipped speeds are the usual muzzle velocities of the guns the game depicts. If the file cannot be read, or has an unknown field, a name the game cannot key, a speed, diameter or length that is not a positive number, or a diameter without a length, every weapon keeps the game's timing and the log says why.

## Weapon geometry

`assets/guns.json` stores measurements for each weapon in `assets/projectiles.json`. The first-person and world models use different scales and origins. Each view records the mesh's `size` and an estimated `front` centre in local XYZ coordinates, with positive Z forward. The baker excludes the arms and separate attachments. It estimates the centre from vertices within 0.002 model units of the front, widening that slice to 0.01 for coarse meshes.

The baker estimates `barrel.length` along the first-person mesh’s Z axis. It measures the Glock’s barrel directly. Other models use the distance from a cartridge, shell or magazine feed landmark to the front. The P90’s horizontal magazine makes its midpoint a rough estimate. Each record gives its `source`. These lengths are in model units. Live shots use the origin and direction in the shot trace.

## Leaning around cover

While aiming, hold **Q** or **E** to lean left or right. On a controller, hold **D-pad left** or **D-pad right**. Release to return to centre. Holding both directions centres the view. At the hip those controls still change weapons.

Change the bindings under **Input → Mouse and Keyboard → Keyboard** or **Input → Controller → Button Bindings**. Look for **Lean Left (Aim)** and **Lean Right (Aim)**.

The player’s feet stay put. The eye and weapon move together by up to 42 cm. At a wall the lean follows its face so you can turn around the exposed side without swinging the view back behind cover. Scenery and props limit the movement. BLACK still handles enemy sight lines and hits.

## Weapon finishes and ammunition

**Gameplay → Silver Textures** selects the silver finish for weapons that have one on difficulties where the profile has earned it. The change takes effect the next time a mission loads.

**Insane** gives every player, squad member and enemy the Gold bonuses on all 17 weapons. Weapons keep their standard finish, including dropped weapons.

**Gameplay → Gold Bonuses** unlocks after all eight Insane missions on this profile. On other difficulties the bonuses apply only to your weapons. This setting and Silver Textures are mutually exclusive and take effect at mission load.

Gold increases fire rate and magazine capacity by 33%. For magazines, Gameplay+ drops the fractional round and rounds up to a multiple of five. The Glock holds 15 rounds, the MP5 holds 110, the WA2000 holds 10, and the RPG and M203 remain single-shot. Reserve ammunition is unchanged.

**Gameplay → M16A2** controls the bonus starting rifle across all difficulties. It defaults to On and applies on the next mission load. Black Ops and Insane offer the rifle from the start. Meet the final Black Ops mission's objective target to use it on the other difficulties.

The Glock 19 keeps its 40,944-triangle first-person mesh with 4K BC3 textures or 2K uncompressed textures on hardware without BC3. In the original renderer, the Silver finish reduces diffuse light where the slide reflects its surroundings. The material maps stay unchanged for ray tracing.

Gameplay+ refines curved edges and reconstructs standard and silver weapon materials from the game disc. First-person and world models have separate texture layouts. For example, the MP5 uses a 2048×1024 texture in hand and a 512×512 texture on the ground.

A background thread estimates the painted lighting on each surface and separates base color, normals, specular strength, roughness and local occlusion. It removes the four-texel dither in DXT3 world reflection masks before estimating roughness. The color pass applies occlusion once. bGraphics uses the normal and roughness maps for traced reflections. The game keeps drawing the original weapon while the maps are being prepared. Unrecognized textures and custom texture replacements keep their own appearance.

**Gameplay → Infinite Ammo** has separate switches for Easy, Normal, Hard, Black Ops and Insane. Changes apply immediately. BLACK replenishes your reserve as you fire and shows 999 on the HUD. You still need to reload.

Silver and the five ammo switches default to On. Locked rewards appear grayed out and Off. Meeting the final mission's objective target unlocks the rewards for that difficulty and all easier ones. Black Ops and Insane include them as soon as you unlock a mission on that difficulty. The switches leave profile progress unchanged.

## Weapon motion

**Picture Setup → Camera → Weapon Motion** scales the sideways kick, roll, backward travel and vibration of the first-person weapon. The default is 100%. While aiming, each stride adds a slight sideways shift and each footfall lifts the sights a little. The sights settle when you stop. Set it to 0% to disable both the extra kick and the walking motion. Standard zoom reduces the extra movement to 35%. Bullet direction and camera aim stay under the game’s control.

## Aim down sights

**Interface → Aim Down Sights → Maximum Zoom** sets the magnification at full aim. **Off** keeps each weapon’s original zoom, including Gameplay+’s 1.2× on the two shotguns. Choose **1.00×** to raise the sights without magnifying the scene, or increase it in **0.01×** steps up to **2.00×**. Magnification is relative to your hip view. The WA2000 always uses BLACK’s original 2× and 5× scope stages, even with Maximum Zoom set to 1.00×.

The other 16 weapons start on **Global**. Set a weapon to **Off** to keep its original zoom even when Maximum Zoom is active, or pick a separate multiplier. All finishes and the suppressed version share the same setting. **Defaults** resets only this page.

**Iron Sights** hides the HUD dot while aiming with the Glock 19, DC3 Elite, .357 Magnum, MP5, Uzi, MAC-10 Elite, AK-47, G36C, both M16 variants, M249, Remington 870 and SPAS-12. The gun moves off the sights to cycle the pump and comes back up if you keep holding aim. Aim just above the front post. With a suppressor on either pistol, aim just above the top of the suppressor. Reloading, throwing a grenade or striking lowers the sights even if you press aim as the last round fires. The dot returns when you release aim. Turn Iron Sights off to use BLACK’s original zoom pose and dot on all weapons.

Spent cases leave the animated ejection port as the weapon moves into and out of aim. BLACK handles their flight and spin.

The AK-47’s front post sits level with the top of the rear notch. The MP5 lines up the rear drum with the front post. During bursts the next shot adds to the movement left by the previous one. The Uzi and MAC-10 kick sideways, roll and climb more, with the strongest kick on the MAC-10. Weapon Motion scales that extra movement.

With Iron Sights enabled, Gameplay+ rounds and slightly widens the MP5 aperture when the first-person model loads. The AK-47 gets a narrow U-notch and a flat-topped front post. The G36C gets a wider rear aperture and a post inside the front hood. The M16 and M16A2 keep their original aperture size with a round opening. The SPAS-12 stock unfolds behind the receiver to clear the notch. These changes work with either finish. Changes to the zoom pose take effect immediately. The sight geometry updates the next time the model loads.

The P90 gets an HC-14-62-style ring sight. Aim with the centre dot. The dot follows the barrel as it pitches and turns. When the housing shifts sideways, the rings slide across the glass until the rim cuts them off. Dust and scuffs stay on the pane. The sight samples the scene ahead of the gun. In low light the white rings and dot give way to a red-orange open T. The optic needs the scene observer available since bRunner 1.0.456. Without it, the P90 keeps the HUD dot.

The Magnum follows the original recoil and wrist motion. It tips up and left as the thumb draws the hammer, with a slightly different angle on each shot. BLACK still controls the cylinder, hammer and timing of the next shot.

## Muzzle flash

Gameplay+ draws first-person gunfire at the game's flash attachment. Each shot seeds one turbulent plume. The primary jet and bright disk give way to a wider flame and cooling smoke. The weapon's size curves, aiming transform and suppressor offset come from BLACK. The M249 expands to 2.0 on its last stage and the Uzi reaches 0.7.

The first-person Magnum also vents briefly between the cylinder and barrel. A warm reflection wraps around the front bevel and fades along the cylinder. The AK-47 and G36C show a dimmer glow through their ejection ports. These effects use the weapon depth buffer and follow recoil and zoom.

The SPAS-12 and Remington use the same projected sizes in place of their separate particle flashes. The SPAS-12 has no billboard opacity, so Gameplay+ supplies its fade. Launchers keep their original effects.

On bRunner 1.0.456 and newer, soldiers use their animated barrel attachments. Gameplay+ hides the six-point sprite during the replacement burst. The original particle geometry and tint still reach the scene lighting pass, and smoke and sparks keep drawing. bGraphics is optional. Older runners retain the original third-person flash.

For comparisons, start bRunner with the [writable HTTP debugger](https://github.com/raonygamer/bFoundry/blob/dev/docs/debug-http.md) and a ready mission. Send `player` with `{"action":"weapon","weapon":"BG1_HVY","rounds":100}` for the M249 or use `BG1_SMG` for the Uzi. The weapon keys are in [guns.json](assets/guns.json). The swap command requires bFoundry 1.1.323 or newer.

## Muzzle Blast

**Audio → Supersonic → Muzzle Blast** generates a new report for each supported shot. It defaults to on. **Muzzle Volume** adjusts the reports from 0 to 200% independently of **Bullet Crack**. Switch Muzzle Blast off to restore the original samples.

A player shot replaces both the main sample and its separate bass layer. The generated shots share the MP5 and M16A2’s 0.82 playback gain so the stock sound files’ volume adjustments no longer affect the balance. The 14 silver variants use their regular weapon’s profile. The bonus M16A2 retains its own profile. The AI uses BLACK’s positional channels at the shooter, with the existing travel delay and air absorption. A nearby bullet’s crack can reach you before the gunshot. The game still chooses which voices to play. Suppressed shots use the same output gain as normal shots. A shorter gas pulse and quicker decay soften the blast while the action and supersonic crack keep their own levels. Unrecognized weapons and requests without an available wave keep their original audio.

Each shot has 900 ms of mono 48 kHz PCM. DirectSound maps 1,814,400 bytes outside console RAM for four player channels and up to 17 world weapon channels. Each channel has its own wave, and the bank is reused across missions. If the bank is unavailable, the original sounds play.

### Weapon and round profiles

Each weapon has its own bass resonance, attack and decay. Barrel length and round affect the initial pulse. Across shots, the generator varies the midrange resonance by up to 4.3%, the high band by 3.6% and the timing by 3.1%. The Magnum opens with a cylinder-gap snap, followed by a low impact and a broader swell. Two decaying noise bands carry the tail without replaying the attack. BLACK’s mixer supplies the room reflections.

AI gunfire uses the distance at arrival. Each doubling beyond the near field costs about 3 dB. The generator removes the original recording’s trim, including the opening mission’s 7× AK boost, and halves BLACK’s ducking of competing shots in dB. The gain before the final fade is `sqrt(priority * r / hypot(r, distance))`, where `r` is twice the weapon’s near distance with a minimum of 20 m. Shots can reach 1,000 m or the level's original limit when longer. The last quarter of that range fades to silence. The volume controls, travel delay, air absorption and speaker placement still apply.

At startup Gameplay+ looks up `guns.json` by weapon ID, then `pressure_scale` by the exact `round` ID in `projectiles.json`. A missing pair leaves the muzzle profile unset. Projectile speed and supersonic cracks work independently.

The levels in `tools/muzzle_audio.json` are provisional sound design settings. A scale of 1 means unity amplitude. The baker multiplies each round’s scale by the fourth root of its reference span divided by the estimated barrel span, limiting that correction to 0.8–1.25. This produces a small level difference between guns using the same round. The scale has no physical pressure units.

Regenerate the catalog with `python3 tools/bake_guns.py /path/to/extracted/disc` or add `--check` to verify it. The tool checks the indexed vertices against the draw bounds and compares level copies. Building the mod uses the checked-in measurements.

### Offline muzzle preview

The preview runs the same generator as the game. Use BG1 for normal shots and SG1 for suppressed shots. Both accept regular and silver weapon keys. Each discharge gets a fresh seed, including a single report for a whole load of buckshot.

From a configured Linux release build, export three dry shots with one second between starts.

```sh
cmake --build out/build/linux-release --target GameplayMuzzlePreview
out/build/linux-release/GameplayMuzzlePreview assets BG1_AK1 ak.wav
out/build/linux-release/GameplayMuzzlePreview assets SG1_AK1 ak-suppressed.wav
```

For the M249 reference, render four shots and then eight, 100 ms apart. The shots overlap through their full decay. The preview scales the complete burst recording to a peak of 29,500 in 16-bit PCM. Use the isolated shots to compare volume between weapons.

```sh
out/build/linux-release/GameplayMuzzlePreview assets BG1_HVY m249-burst.wav --burst
```

Choose a new destination each time. The WAV excludes room reflections, impacts and bullet cracks. The preview runs without starting BLACK.

## Sound Travel

The game plays a gunshot, a bullet's impact or an explosion, and lets every AI character hear a shot or an impact, the moment it happens. Gameplay+ makes each wait for its sound: you hear it once its distance from the camera, over the speed of sound in air, 343 m/s, has passed in game time, and each AI character notices it once the sound has crossed the distance to that character. A rifle fired 340 m away is heard a second late, after a bullet faster than sound has already arrived; the bullet's impact is heard once it has landed and its sound has come back. A sound that would arrive within half a frame plays as before. Each frame the game plays only the nearest of the impacts that compete, such as several bullets striking at once, and leaves some to chance; an impact waits only once the game has chosen to play it, so the same impacts play as without Gameplay+.

Some of the game's impact recordings begin with a silence of their own, which Gameplay+ takes off their wait. A bullet's hit on a body is the longest, 114 ms or more before it can be heard: one within about 39 m plays the moment it lands, as in the game, and a farther one is heard once its sound has travelled.

A weapon using BLACK’s burst loop keeps the delay its burst started with until it stops firing. Generated automatic fire uses individual shot signals so the loop timer cannot add shots. An AI character hears a shot that is still on its way even if the shooter has since died or dropped the weapon. An explosion's blast, the part the game schedules to follow it and its bass wait for its sound; the debris the game scatters around the camera and the sounds of buildings and vehicles breaking apart keep the game's timing. The player's own gunshots play at once, as the player is where they are fired.

Far sounds are also duller. Air absorbs a sound's high frequencies much more than its low ones, about as the square of the frequency, which the game's sounds do not model: they only grow quieter with distance. Gameplay+ filters each sound the game places in the world by the air between it and the camera, as ISO 9613-1 gives it for air at 20 °C and 50 % humidity: 44 dB a kilometre at 5 kHz, so a rifle 200 m away has lost 9 dB at 5 kHz, and one 400 m away 18 dB, while its low boom loses almost nothing. This needs bRunner's mixer from 30637c1 or later.

## Supersonic Crack

A bullet faster than sound drags a cone of shock behind it. Where the cone sweeps past you, you hear its crack: a sharp N-shaped pressure wave, a jump up, a fall below the air's pressure and a jump back, a fraction of a millisecond long. The game instead plays a bullet-by, a whiz, the moment an enemy's shot misses or hits near the camera, and on most of the player's own hits.

Gameplay+ replaces the bullet-by for supersonic rounds with a known calibre. It checks each segment of the bullet’s path, including ricochets, and plays the strongest shock from the point on that path where it originated. A shot whose cone misses the camera makes no crack. Snipers keep the game’s separate “Sniper In” warning.

The two edges of the N wave are separated by the calculated shock duration. At 48 kHz that can be just ten samples. The ground reflection has its own delay and duration. Gameplay+ scatters echoes at eighth-sample intervals. A short burst of lower midrange gives the first 10 ms more weight. The remaining echoes decay with an 18 ms time constant. Shorter pulses get denser echoes to maintain the playback level. The decay and scattering are tuned by ear. The crack also feeds BLACK’s reverb, so the current room controls the longer echoes.

Under **Audio → Supersonic**, **Bullet Crack** switches between synthesized cracks and the original bullet-bys. **Crack Volume** runs from 0 to 200%. At 100%, cracks play at the previous 200% setting. The distance response follows sound exposure and reaches unity around a 7.62 mm pass at 5 m. Gain above channel unity goes through a soft peak limiter. **Muzzle Volume** stays independent. **Own Bullet Whiz** restores the original bullet-by on the player’s own hits.

The cracks play from a few short waves Gameplay+ keeps in the level's sound memory, 75 KB in all. If a level leaves no room for them, its bullet-bys play as the game plays them and the log says so.

## Saves

The game keeps a profile save, named Profile in English, holding its three profile slots in one signed file. Gameplay+ keeps INSANE progress in a second file of the same save, `GameplayEnhancements`, written and read by the game's own save routines just after its own file. That file is the same size as the game's and signed by the game in the same way. The game's own file is never changed.

A save without this file loads with INSANE unplayed, and the next save writes it. If the file cannot be read or fails its signature, INSANE also starts unplayed, and the log says why. If writing it fails, the game reports a failed save.

## Install

Use bFoundry 1.4.28 or a later 1.x release. bRunner 1.1.5 includes bFoundry 1.4.31. Gameplay+ works on its own. For co-op, install bMultiplayer on every machine and match the active mods and versions. The `.bmod` includes Linux and Windows AMD64 and Android ARM64 libraries. Place the package in `mods/` or choose **Mods → Installed → Import**, select the file and restart. On Android you can also place it in `Android/media/dev.raony.brunner/mods/` before starting bRunner.

## Build

Link `GameplayEnhancements::SDK` to use [SightStrip](include/gameplay/SightStrip.hpp) and [CampaignRules](include/gameplay/network/CampaignRules.hpp) from another native mod. Declare the mod dependency in your manifest so the loader starts it first. Build against the same SDK revision and toolchain as the installed library.

Place bRunner with its submodules beside this checkout or set `BRUNNER_SOURCE_DIR`. Use the bFoundry headers from that checkout. The build compiles and embeds both shader stages with `glslc` from PATH, `VULKAN_SDK` or the Android NDK under `ANDROID_NDK_HOME`.

```sh
cmake --preset linux-release
cmake --build --preset linux-release -j "$(( $(nproc) * 4 / 5 ))" --target GameplayEnhancements brunner-tests
out/build/linux-release/tests/brunner-tests --list
ctest --test-dir out/build/linux-release --output-on-failure
```

The package and its `.bmod` are written under the build directory. They contain no game data.
