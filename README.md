# Gameplay+

Gameplay+ adds the **INSANE** difficulty to BLACK's campaign and counts it on the **Operator Profile**, and fires each weapon's shots at its own projectile speed.

## INSANE

INSANE appears on the difficulty page below **Black Ops**. A mission opens on INSANE once its Hard play has met the objective target, which fills Hard's completion mark. Black Ops' own unlocks do not apply.

INSANE plays the Black Ops mission as the game plays it: the same objectives, targets and enemies. It keeps its own results beside Black Ops'. The game's Black Ops progress, unlocks and rewards stay as they are, and INSANE unlocks and rewards nothing. The mission information, results and briefing name the difficulty INSANE. Career totals such as play time and headshots count INSANE missions, as they count every other mission.

## Operator Profile

The completion counts each INSANE mission completed with Black Ops' share: 10 more shares on top of the game's 100. The percent shown is the shares earned out of 110, rounded down, so a profile at the game's 100% shows 90% until INSANE is done.

The rank stays the game's own. Once every mission of the game is complete, the rank reads **Black Ops** with a star. A second star follows once every INSANE mission is complete too, at 100%.

## Projectile Speeds

The game launches the player's bullets at its own speed, and delays other shots' distant hits as if every weapon fired at 144 m/s. Gameplay+ gives each weapon listed in `assets/projectiles.json` its own speed: its bullets travel at it, and its delayed hits wait their distance over it. Weapons the file leaves out keep the game's timing.

The file maps each weapon's name in the game to its speed in metres per second, with an optional `name` for people reading it:

```json
{
  "weapons": {
    "BG1_SNR": { "name": "Walther WA2000, .300 Winchester Magnum", "speed": 910 }
  }
}
```

A weapon's name is up to 12 of `A`–`Z`, `0`–`9`, `_`, `-` and `/`, in either case, as the game keys it. The shipped speeds are the usual muzzle velocities of the guns the game depicts. If the file cannot be read, or has an unknown field, a name the game cannot key or a speed that is not a positive number, every weapon keeps the game's timing and the log says why.

## Saves

The game keeps a profile save, named Profile in English, holding its three profile slots in one signed file. Gameplay+ keeps INSANE progress in a second file of the same save, `GameplayEnhancements`, written and read by the game's own save routines just after its own file. That file is the same size as the game's and signed by the game in the same way. The game's own file is never changed.

A save without this file loads with INSANE unplayed, and the next save writes it. If the file cannot be read or fails its signature, INSANE also starts unplayed, and the log says why. If writing it fails, the game reports a failed save.

## Install

Import `gameplay-enhancements@<version>.bmod` through **Mods → Import** and restart. Gameplay+ needs bFoundry 1.1.294 or later in the 1.x series, with mod API 62.

## Build

Place bRunner with its submodules beside this checkout or set `BRUNNER_SOURCE_DIR`.

```sh
cmake --preset linux-release
cmake --build --preset linux-release -j "$(( $(nproc) * 4 / 5 ))" --target GameplayEnhancements GameplayCompletionTests GameplayProgressFileTests GameplayProjectileTableTests
ctest --test-dir out/build/linux-release --output-on-failure
```

The package and its `.bmod` are written under the build directory. They contain no game data.
