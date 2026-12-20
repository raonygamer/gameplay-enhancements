# Gameplay+

Gameplay+ adds the **INSANE** difficulty to BLACK's campaign and counts it on the **Operator Profile**, fires each weapon's shots at its own projectile speed, lets gunfire, impacts and explosions be heard only once their sound has travelled, duller the farther it came, and gives supersonic bullets their crack.

## INSANE

INSANE appears on the difficulty page below **Black Ops**. A mission opens on INSANE once its Hard play has met the objective target, which fills Hard's completion mark. Black Ops' own unlocks do not apply.

INSANE plays the Black Ops mission with the same objectives, targets and enemies, and fights harder:

- Enemies' bullets do 50 % more damage, and enemies enter the level with a third less health.
- You carry one health pack at most, and it heals a quarter of what it heals on Black Ops. The small packs that heal you as you pick them up heal as much as on Black Ops.
- You carry three weapons instead of two. The same button switches through the three in turn. With a slot free, picking up a weapon fills it; with all three full, it replaces the weapon in your hands, as on Black Ops. A checkpoint gives back all three. The game keeps two weapons' first-person models loaded, so a second switch right after the first waits until the third's has loaded.
- Your shots and the enemies' spread half as wide. The crosshair may still show the game's spread.
- A sniper's opening shot, its first, or its first after 10 s without firing, misses you so that you see it land: it is aimed at the ground 5 to 20 m ahead of you, inside your view where a mark there keeps the shot clear of you by as far as it may stray. Whatever lies on its way, a wall or a slope, stops it sooner.
- A WA2000 bullet fired from at least 50 m away and from above, its shooter's feet at least 1° up from yours, kills you outright, even from a burst the game fires to do no damage. Nothing else does more than its damage.

The difficulty page sums these up in INSANE's description.

It keeps its own results beside Black Ops'. The game's Black Ops progress, unlocks and rewards stay as they are, and INSANE unlocks and rewards nothing. The mission information, results and briefing name the difficulty INSANE. Career totals such as play time and headshots count INSANE missions, as they count every other mission.

## Operator Profile

The completion counts each INSANE mission completed with Black Ops' share: 10 more shares on top of the game's 100. The percent shown is the shares earned out of 110, rounded down, so a profile at the game's 100% shows 90% until INSANE is done.

The rank stays the game's own. Once every mission of the game is complete, the rank reads **Black Ops** with a star. A second star follows once every INSANE mission is complete too, at 100%.

## Projectile Speeds

The game launches the player's bullets at its own speed, and delays other shots' distant hits as if every weapon fired at 144 m/s. Gameplay+ gives each weapon listed in `assets/projectiles.json` its own speed: its bullets travel at it, and its delayed hits wait their distance over it. Weapons the file leaves out keep the game's timing.

The file maps each weapon's name in the game to its speed in metres per second, optionally its bullet's `diameter` and `length` in millimetres, both or neither, and an optional `name` for people reading it:

```json
{
  "weapons": {
    "BG1_SNR": { "name": "Walther WA2000, .300 Winchester Magnum", "speed": 940, "diameter": 7.82, "length": 35.6 }
  }
}
```

A weapon's name is up to 12 of `A`–`Z`, `0`–`9`, `_`, `-` and `/`, in either case, as the game keys it. The shipped speeds are the usual muzzle velocities of the guns the game depicts. If the file cannot be read, or has an unknown field, a name the game cannot key, a speed, diameter or length that is not a positive number, or a diameter without a length, every weapon keeps the game's timing and the log says why.

## Sound Travel

The game plays a gunshot, a bullet's impact or an explosion, and lets every AI character hear a shot or an impact, the moment it happens. Gameplay+ makes each wait for its sound: you hear it once its distance from the camera, over the speed of sound in air, 343 m/s, has passed in game time, and each AI character notices it once the sound has crossed the distance to that character. A rifle fired 340 m away is heard a second late, after a bullet faster than sound has already arrived; the bullet's impact is heard once it has landed and its sound has come back. A sound that would arrive within half a frame plays as before. Each frame the game plays only the nearest of the impacts that compete, such as several bullets striking at once, and leaves some to chance; an impact waits only once the game has chosen to play it, so the same impacts play as without Gameplay+.

Some of the game's impact recordings begin with a silence of their own, which Gameplay+ takes off their wait. A bullet's hit on a body is the longest, 114 ms or more before it can be heard: one within about 39 m plays the moment it lands, as in the game, and a farther one is heard once its sound has travelled.

An automatic weapon keeps the delay its burst started with until it stops firing, so its bursts keep their rhythm. An AI character hears a shot that is still on its way even if the shooter has since died or dropped the weapon. An explosion's blast, the part the game schedules to follow it and its bass wait for its sound; the debris the game scatters around the camera and the sounds of buildings and vehicles breaking apart keep the game's timing. The player's own gunshots play at once, as the player is where they are fired.

Far sounds are also duller. Air absorbs a sound's high frequencies much more than its low ones, about as the square of the frequency, which the game's sounds do not model: they only grow quieter with distance. Gameplay+ filters each sound the game places in the world by the air between it and the camera, as ISO 9613-1 gives it for air at 20 °C and 50 % humidity: 44 dB a kilometre at 5 kHz, so a rifle 200 m away has lost 9 dB at 5 kHz, and one 400 m away 18 dB, while its low boom loses almost nothing. This needs bRunner's mixer from 30637c1 or later.

## Supersonic Crack

A bullet faster than sound drags a cone of shock behind it. Where the cone sweeps past you, you hear its crack: a sharp N-shaped pressure wave, a jump up, a fall below the air's pressure and a jump back, a fraction of a millisecond long. The game instead plays a bullet-by, a whiz, the moment an enemy's shot misses or hits near the camera, and on most of the player's own hits.

For each weapon the projectile table lists faster than sound and with a calibre, Gameplay+ plays the crack in place of the bullet-by. A sniper's shot keeps the game's "Sniper In" whoosh as well, which plays at the camera the moment the sniper fires, ahead of the crack. It follows each shot's path as the game traces it, from the muzzle and from each ricochet, and works out where the cone reaches the camera: the crack comes from the point of the path the bullet was at when it sent it, and arrives when the cone gets there, which a listener far beside the path hears after the bullet has passed. Its loudness and length follow Whitham's theory of a slender projectile's shock from the bullet's Mach number, diameter and length and the distance from its path: a 5.56 mm round 1 m away makes about 1000 Pa, falling as the distance to the power ¾. So short a wave is mostly above what a speaker and the ear take in, and would play as a faint tick: Gameplay+ plays one shorter than 1 ms as 1 ms of the same energy, so it sounds as loud as its pressure over its length makes it, and sets its volume by that energy, the sound exposure, full for about that of a 7.62 mm round passing 5 m away. Beside the crack straight from the path comes its reflection off the ground under the player, as loud as the cone where it meets the camera's image below the ground and a little later, its 70 % that the ground gives back. After them comes a tail, the shock scattered back by what stands around: without it, a crack ends so soon that the ear takes it for far quieter than a gunshot of the same peak. Its height, half the crack's, and its decay, 30 ms, are tuned rather than worked out from the place. Gameplay+ renders each crack band-limited at 48 kHz and plays it through the game's pass-by player, placed where it came from, with the bullet-by's speaker gains, so the air between also dulls it. A shot that never brings its cone to the camera, such as the player's own, makes no crack and no whiz. Weapons without a calibre, or slower than sound, keep the game's bullet-by.

**Audio → Supersonic** holds its settings: **Bullet Crack** turns it off, which brings the game's bullet-bys back; **Crack Volume** scales it from 0 to 200 %; and **Own Bullet Whiz** brings back the game's bullet-by on the player's own hits.

The cracks play from a few short waves Gameplay+ keeps in the level's sound memory, 75 KB in all. If a level leaves no room for them, its bullet-bys play as the game plays them and the log says so.

## Saves

The game keeps a profile save, named Profile in English, holding its three profile slots in one signed file. Gameplay+ keeps INSANE progress in a second file of the same save, `GameplayEnhancements`, written and read by the game's own save routines just after its own file. That file is the same size as the game's and signed by the game in the same way. The game's own file is never changed.

A save without this file loads with INSANE unplayed, and the next save writes it. If the file cannot be read or fails its signature, INSANE also starts unplayed, and the log says why. If writing it fails, the game reports a failed save.

## Install

The release `.bmod` includes Linux and Windows AMD64 and Android ARM64 libraries for bRunner 1.0.443 and bFoundry 1.1.310 (mod API 62). Choose **Mods → Import**, select the file and restart. On Android you can also place it in `Android/media/dev.raony.brunner/mods/` before starting bRunner.

## Build

Place bRunner with its submodules beside this checkout or set `BRUNNER_SOURCE_DIR`.

```sh
cmake --preset linux-release
cmake --build --preset linux-release -j "$(( $(nproc) * 4 / 5 ))" --target GameplayEnhancements GameplayCompletionTests GameplayProgressFileTests GameplayProjectileTableTests GameplayDelayLineTests GameplayLeadInTests GameplayAirTests GameplayMachConeTests GameplayNWaveTests GameplayCrackSoundTests GameplaySniperShotTests GameplaySlotOrderTests
ctest --test-dir out/build/linux-release --output-on-failure
```

The package and its `.bmod` are written under the build directory. They contain no game data.
