#!/usr/bin/env python3
"""Check Gameplay+ rules in independent copies of BLACK using bMultiplayer's live harness."""

import argparse
import json
from pathlib import Path
import struct
import sys
import tempfile
import time


def settings(gold):
    return {"golden_textures": gold, "silver_textures": not gold, "m16a2": not gold,
            "infinite_ammo_easy": not gold, "infinite_ammo_black_ops": not gold,
            "infinite_ammo_insane": not gold}


def preferences(client):
    path = client.root / "mods/data/gameplay-enhancements/settings.json"
    return json.loads(path.read_text())["gameplay-enhancements"]


def start_insane(host, mission=None):
    """Use a profile with INSANE unlocked and NORMAL focused in Difficulty Select."""
    from lobby import press
    from progression import page
    if not mission:
        # Configured hosts are already in the room after profile selection.
        assert host.probe()["slot"] == 0
        press(host, "Return")
        host.wait(lambda: page(host) == "MissionModeSelect", "open the campaign selector", 8)
        assert host.probe()["slot"] == 0
    time.sleep(2.6)
    if mission is not None:
        press(host, *(["Up"] * 7 + ["Down"] * mission))
        time.sleep(.6)
    press(host, "Return")
    host.wait(lambda: page(host) == "Difficulty", "show difficulty select")
    time.sleep(2.7)
    if not mission:
        press(host, "Down", "Down", "Down")
    press(host, "Return")
    host.logged("insane: start mission=" + (str(mission) if mission is not None else ""), 6)
    for _ in range(20):
        time.sleep(1)
        if host.call("mission").get("mission"):
            break
        press(host, "Return")
    host.wait(lambda: host.probe("rewards").get("settings"), "load the host's weapons")
    assert host.call("player", action="invulnerable", enabled=True).get("ok")


def results(client):
    """Read v1 INSANE records in the first test slot after BLACK finishes saving."""
    path = next((client.root / "storage").rglob("GameplayEnhancements"))
    data = path.read_bytes()
    assert struct.unpack_from("<4sI", data) == (b"GPL+", 1)
    return [struct.unpack_from("<i", data, 8 + 32 * i)[0] for i in range(8)]


def finish(host, guest):
    from progression import page, save, title
    host.probe("victory")
    totals = host.probe("objectives")["counts"]
    assert totals[0] == 1
    guest.wait(lambda: guest.probe("objectives").get("counts") == totals, "share the final objective", 4)
    for client in (host, guest):
        client.wait(lambda: page(client).startswith("Results"), "reach the INSANE results")
    time.sleep(2)
    save(guest)
    title(guest)
    save(host)
    host.wait(lambda: page(host) == "MissionModeSelect", "return to the mission list")
    assert results(host) == results(guest), (results(host), results(guest))


def campaign(party, host):
    """Trigger only the host's last objective in each level and read both saves back."""
    from campaign import ready
    guest = party.add("Guest", settings=settings(False))
    guest.boot()
    for mission in range(8):
        start_insane(host, mission)
        guest.wait(lambda: guest.lines().count("multiplayer: restored ") > mission, "receive this level", 60)
        assert guest.call("player", action="invulnerable", enabled=True).get("ok")
        ready(host, guest)
        owner, visitor = (c.probe("rewards") for c in (host, guest))
        assert owner["level"] == visitor["level"] and owner["difficulty"] == visitor["difficulty"] == 3
        assert len(owner["settings"]) == 17 and owner["settings"] == visitor["settings"]
        guest.logged(f"insane: joined mission={mission} recording=true")
        finish(host, guest)
        assert results(guest)[mission] in (1, 2), results(guest)
        print(f"INSANE mission {mission + 1} saved on both copies", flush=True)

    # Restart the completed host with a guest that still has the original save.
    guest.close()
    host.close()
    run(party, "gold", host.root / "storage")


def reserve_gap(party, host):
    """A temporary network gap cannot turn the host's finite ammunition into unlimited reserves."""
    from campaign import ready
    from link import Link
    with Link(party.port) as link:
        guest = party.add("Guest", port=link.port, settings=settings(False))
        guest.join()
        ready(host, guest)
        guest.logged("host infinite ammo false", 5)
        assert preferences(guest)["infinite_ammo_easy"]
        restores = guest.lines().count("local ammo rules restored")
        for stream in ("value", "down"):
            packets = link.filtered
            link.block = stream
            time.sleep(2.6)
            before = sum(guest.probe("rewards")["ammo"])
            rounds = guest.probe()["rounds"]
            guest.key("Mouse1", .45)
            assert guest.probe()["rounds"] < rounds
            guest.key("r")
            guest.wait(lambda: sum(guest.probe("rewards")["ammo"]) < before,
                       "spend finite reserves while packets are missing", 6)
            assert guest.lines().count("local ammo rules restored") == restores
            assert link.filtered > packets
            link.block = None
            guest.wait(lambda: guest.probe()["animation"] == 0, "complete reload", 6)
            time.sleep(1)
            print(f"Host reserves held through {stream} loss", flush=True)
        guest.probe("stop")
        guest.wait(lambda: guest.lines().count("local ammo rules restored") > restores,
                   "restore local ammunition on disconnect", 4)
        assert preferences(guest)["infinite_ammo_easy"]


def run(party, case, host_profiles=None):
    from campaign import ready
    gold = case != "silver"
    original = party.profiles
    party.profiles = host_profiles or original
    party.gameplay = case != "retail"
    host = party.add("Host", host=True, settings=settings(gold) if party.gameplay else None)
    party.gameplay = True
    party.profiles = original
    host.boot()
    time.sleep(3.5 if case in ("insane", "campaign") else 2)
    if case == "campaign":
        campaign(party, host)
        return
    if case == "insane":
        start_insane(host)
    else:
        host.enter(3)

    if case == "reserve-gap":
        reserve_gap(party, host)
        return

    guest = party.add("Guest", settings=settings(not gold))
    guest.join()
    ready(host, guest)
    left, right = (client.probe("rewards") for client in (host, guest))
    assert len(left["settings"]) == len(right["settings"]) == 17
    for field in ("level", "difficulty", "bonus", "silver", "weapon", "settings"):
        assert left[field] == right[field], (field, left[field], right[field])
    if case != "retail":
        assert right["silver"] == (not gold)
    reserves = bool(left["silver"]) if case == "retail" else not gold
    guest.logged(f"host infinite ammo {str(reserves).lower()}", 5)
    for key, value in settings(not gold).items():
        assert preferences(guest)[key] == value
    if case == "insane":
        assert left["difficulty"] == 3
        for client in (host, guest):
            client.logged("insane: weapon slots=3", 5)
        guest.logged("recording=true", 5)
        assert [row[1] for row in right["settings"]][14:16] == [15, 110]
        finish(host, guest)
    elif case == "gold":
        assert right["settings"][14][1] == 15, "Gold requires a host profile with all eight INSANE missions complete"
        guest.key("Mouse1", .6)
        guest.key("r")
        guest.wait(lambda: sum(guest.probe("rewards")["ammo"]) < sum(right["ammo"]), "spend the host's finite reserves", 7)
    else:
        assert right["settings"][14][1] == 12
    guest.probe("stop")
    guest.logged("local ammo rules restored", 4)
    print(f"{case} passed for all 17 weapon definitions and local preferences", flush=True)


def main():
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runner", type=Path, default=root / "bRunner")
    parser.add_argument("--multiplayer", type=Path, default=root / "bMultiplayer")
    parser.add_argument("--mods", type=Path, required=True)
    parser.add_argument("--game", type=Path)
    parser.add_argument("--profiles", type=Path)
    parser.add_argument("--host-profiles", type=Path, help="use different initial storage for the host")
    parser.add_argument("--case", choices=("gold", "silver", "insane", "retail", "campaign", "reserve-gap"), required=True)
    args = parser.parse_args()
    if not __debug__:
        parser.error("run with Python assertions enabled")
    sys.path.insert(0, str(args.multiplayer.resolve() / "tests/coop"))
    from party import Party
    runner = args.runner.resolve()
    disc = (args.game or runner / "run/game.iso").resolve()
    profiles = (args.profiles or runner / "run/storage").resolve()
    with tempfile.TemporaryDirectory(prefix="gameplay-guest-") as directory:
        with Party(Path(directory), runner, args.mods.resolve(), disc, profiles) as party:
            run(party, args.case, args.host_profiles.resolve() if args.host_profiles else None)


if __name__ == "__main__":
    main()
