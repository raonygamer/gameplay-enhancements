#!/usr/bin/env python3
"""Check Gameplay+ rules in independent copies of BLACK using bMultiplayer's live harness."""

import argparse
import json
import math
from pathlib import Path
import re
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


def start_insane(host, mission=None, *, initial=True):
    """Select INSANE from the saved difficulty. Subsequent missions retain this choice."""
    from lobby import press
    from progression import page
    if initial:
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
    if initial:
        press(host, *(["Down"] * (4 - host.party.difficulty_focus)))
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


def arsenal(host, guest):
    """Cycle all three INSANE slots and compare every magazine with the server after a drop and pickup."""
    from inventory import contents, landed, take
    assert host.call("enemy", action="freeze_all", enabled=True)["ok"]
    seat = guest.probe("lobby")["slot"]

    def carried():
        return sorted(slot for slot in contents(guest)["slots"] if slot[0] >= 0)

    def balance():
        return sorted(slot[:2] for slot in host.probe("balance", slot=seat)["slots"])

    def collect(weapon, expected):
        drop = landed(host, guest, 2)
        assert drop["variant"] == weapon, drop
        take(guest, drop["position"])
        guest.wait(lambda: carried() == expected == balance(), "agree on the guns and their magazines", 9)
        guest.wait(lambda: guest.probe("rewards")["weapon"] == weapon and not guest.probe()["animation"],
                   "raise the recovered weapon", 6)

    # Two clear floor patches in Veblensk. Only place guns resident in the first unit.
    assert len(contents(guest)["slots"]) == 3 and carried() == [[0, 20]]
    for weapon, rounds in ((5, 80), (1, 10)):
        x, z = -40.82 + len(carried()) * .8, 36.848
        floor = host.probe("surface", **{"from": [x, 0., z], "to": [x, -15., z]})
        assert not floor["clear"] and not floor["prop"]
        point = [x, floor["point"][1] + 1., z]
        assert host.probe("loose", variant=weapon, point=point, velocity=[0., -1., 0.])["ok"]
        collect(weapon, sorted([*carried(), [weapon, rounds]]))

    original = balance()
    sequence = [guest.probe("rewards")["weapon"]]
    for _ in range(3):
        guest.key("e", .21)
        guest.wait(lambda: guest.probe("rewards").get("weapon", -1) not in (-1, sequence[-1])
                   and not guest.probe()["animation"], "finish switching weapons", 6)
        sequence.append(guest.probe("rewards")["weapon"])
        assert carried() == original == balance()
    assert sequence == [1, 5, 0, 1], sequence
    guest.key("b", .12)
    remaining = [slot for slot in original if slot[0] != sequence[0]]
    guest.wait(lambda: carried() == remaining == balance(), "remove the dropped weapon", 9)
    guest.wait(lambda: contents(guest)["slots"][2][0] == -1, "move the waiting gun into the vacant slot", 5)
    collect(sequence[0], original)
    print(f"Three-slot cycle {sequence}, drop and recovery matched {original}", flush=True)


def incoming(host, guest):
    """Observe the same AK patrol firing at both operators on INSANE."""
    from targeting import engage, freeze, watch_shooter
    # The squad can wound the chosen soldier in the opening firefight. Check the patrol before isolating him.
    patrol = [actor["health"] for actor in host.probe("actors", targets=True)["actors"]
              if actor["type"] >= 0x24 and actor["health"] > 0]
    assert patrol and max(patrol) == 67, patrol
    target, shooter, _, _, _, home, _ = watch_shooter(host, guest)
    # Read the equipped gun even when the shooter was outside the camera.
    assert shooter["weapon"] == 5, shooter
    near = [-72.4, -3.698, 33.92]
    far = [-69.34, -3.698, 35.15]
    for victim in (guest, host):
        assert victim.call("player", action="invulnerable", enabled=False)["ok"]
        start = victim.probe()["health"]
        assert start == 750, start
        engage(host, guest, home, *((near, far) if victim is host else (far, near)))
        victim.wait(lambda: victim.probe()["health"] < start, "take fire from the patrol", 18)
        freeze(host, True)
        # More than one hit can be delivered in a single health update.
        damage = start - victim.probe()["health"]
        assert target()["weapon"] == 5 and damage > 0 and damage % 39 == 0, damage
        print(f"{victim.name} lost {damage:g} HP to the AK ({int(damage / 39)} × 39)", flush=True)


def encounters(host, guest):
    """Admit a screened post once, then skip a second post already visible to the guest."""
    first, second = 0x47502B5300000101, 0x47502B5300000102
    corner = [-43.3327, -3.5655, 30.3297]
    crossing = [-38.5555, -3.4955, 66.6308]
    approach = [-36.4548, -3.5058, 65.0923]
    final = [-117.4479, -3.5058, 58.8783]
    prefix = "encounters: level 0 unit 1 post "
    seat = guest.probe("lobby")["slot"]

    def defenders(client, key):
        return [actor for actor in client.probe("actors")["actors"] if actor["key"] == key]

    def place_guest(point):
        guest.move(point)
        host.wait(lambda: any(actor["partner"] == seat and math.dist(actor["position"][:3], point) < .6
                              for actor in host.probe("actors")["actors"]), "place the guest on the approach", 6)

    for client in (host, guest):
        client.logged("encounters: level 0 unit 1 load ", 6)
        assert not defenders(client, first) and not defenders(client, second)
    # Cross the first volume with both players behind the corner.
    place_guest(approach)
    host.move(crossing)
    host.logged(prefix + "1 arrived", 6)
    for client in (host, guest):
        def occupied():
            actors = defenders(client, first)
            return (len(actors) == 1 and actors[0].get("held") == "BG1_SMG"
                    and math.dist(actors[0]["position"][:3], corner) < .4)

        client.wait(occupied, "see one Uzi defender at the corner", 8)
    host.move([-37.7311, -3.5058, 68.8832])
    time.sleep(.3)
    host.move(crossing)
    time.sleep(.4)
    assert host.lines().count(prefix + "1 ") == 1
    for client in (host, guest):
        assert len(defenders(client, first)) == 1

    # Jumping to the last approach with every opening enemy frozen would fill
    # the AI pool before the host could test the guest's view of this arrival.
    for actor in host.call("enemies")["actors"]:
        if actor["type"] >= 0x24 and math.dist(actor["position"][:3], corner) > .6:
            assert host.call("enemy", action="remove", slot=actor["slot"])["ok"]
    # Two of BLACK's linked guards can return. Leave those guards and the new post alone.
    host.wait(lambda: sum(actor["type"] >= 0x24 and not actor["state"]
                          for actor in host.probe("actors")["actors"]) <= 3, "retire the frozen opening patrol", 6)

    # The guest can see the next position from the far side of the bend.
    place_guest([-130.9347, -3.6126, 39.279])
    host.move(final)
    host.logged(prefix + "2 exposed to team", 6)
    place_guest([-116.1133, -3.5058, 60.3736])
    host.move([-118.9639, -3.5058, 57.5674])
    time.sleep(.3)
    host.move(final)
    time.sleep(.8)
    assert host.lines().count(prefix + "2 ") == 1 and prefix not in guest.lines()
    assert not defenders(host, second) and not defenders(guest, second)
    print("Both players saw one Uzi defender. The host skipped the exposed post once.", flush=True)


def tactics(host, guest):
    """Keep the guest in the patrol's sight and follow one actual angle change on both machines."""
    from combat import enemies
    from targeting import engage, freeze, watch_shooter
    _, _, _, local, remote, home, _ = watch_shooter(host, guest)
    assert local != remote
    # watch_shooter moved the allies away. Release all controllers so waiting paths can finish.
    for body in host.call("enemies")["actors"]:
        if body["frozen"]:
            assert host.call("enemy", action="freeze", slot=body["slot"], enabled=False)["ok"]
    before = len(host.lines())
    trace = re.compile(rf"insane tactics: (hold|peek|displace) soldier (\d+) partner -?\d+ target {remote} "
                       r"from ([-.0-9]+),([-.0-9]+) to ([-.0-9]+),([-.0-9]+)")
    previous, fired = {}, set()
    best = 0.

    def reached():
        nonlocal best
        patrol = {a["target_id"]: a for a in host.probe("actors", targets=True)["actors"]
                  if a["partner"] == 15 and a["type"] >= 0x24 and not a["state"] and a["health"] > 0}
        for actor in patrol.values():
            key, index = actor["key"], actor["selected"]
            rounds = actor.get("rounds", 0)
            if index >= 0 and actor["targets"][index][:2] == [remote, 1] and rounds < previous.get(key, 0):
                fired.add(key)
            previous[key] = rounds
        for reason, identity, x, z, to_x, to_z in trace.findall(host.lines()[before:]):
            source = patrol.get(int(identity))
            if not source or source["key"] not in fired:
                continue
            replica = enemies(guest).get(source["key"])
            if not replica:
                continue
            origin = float(x), float(z)
            goal = float(to_x), float(to_z)
            current, mirrored = (tuple(actor["position"][i] for i in (0, 2)) for actor in (source, replica))
            # BLACK can interrupt the move to reload. Require real progress toward the same goal on both machines.
            progress = math.dist(origin, goal) - max(math.dist(current, goal), math.dist(mirrored, goal))
            best = max(best, progress)
            if progress >= 1.8 and math.dist(current, mirrored) < .45:
                return reason, math.dist(origin, current), math.dist(origin, mirrored)
        return False

    # The patrol can stop at different posts. Give the guest time to draw a reaction at each open patch.
    # The host stays out of sight. No forced targeting, enemy movement or extra fire.
    positions = ([-69.34, -3.698, 35.15], [-72.4, -3.698, 33.92], [-75.35, -3.698, 36.8])
    for point in positions:
        engage(host, guest, home, home, point)
        try:
            reason, travelled, replicated = host.wait(reached, "see both copies change the patrol's firing angle", 8)
            break
        except TimeoutError:
            state = guest.probe()
            print(f"Guest {remote} at {point}, health {state['health']}, shooters {fired}, "
                  f"best shared advance {best:.2f} m", flush=True)
            if point == positions[-1] or state["state"] in (2, 3):
                raise
    freeze(host, True)
    assert "insane tactics:" not in guest.lines()
    print(f"Patrol changed angle against guest ({reason}), host {travelled:.2f} m, guest {replicated:.2f} m", flush=True)


def treatment(host, guest):
    """Use a carried pack and field dressing from identical wounds on both operators."""
    from inventory import approach_kit, full_pouch
    from lobby import press

    assert host.call("enemy", action="freeze_all", enabled=True)["ok"]
    slot = guest.probe("lobby")["slot"]

    def pickup(client, variant):
        point = client.probe()["position"][:3]
        point[0] += 2 if client is guest else -2
        available, offered = approach_kit(host, client, point, variant)
        host.wait(lambda: not available() and not offered(), "consume the same kit on both sides", 6)

    def injure(client, current):
        if client is guest:
            assert host.probe("hurt", slot=slot, amount=current - 262.5)["ok"]
        else:
            assert host.call("player", action="health", fraction=.35)["ok"]
        client.wait(lambda: abs(client.probe()["health"] - 262.5) < .001, "apply the server wound", 5)

    for client, other in ((guest, host), (host, guest)):
        before = other.probe()
        start = client.probe()
        assert start["health"] == 750
        pickup(client, 0)
        assert client.probe()["health_packs"] == 1
        if client is guest:
            assert host.probe("balance", slot=slot)["packs"] == 1
        injure(client, 750)
        press(client, "h")
        client.wait(lambda: not client.probe()["health_packs"], "consume one carried pack", 6)
        if client is guest:
            host.wait(lambda: not host.probe("balance", slot=slot)["packs"], "debit the guest once", 6)
        # BLACK heals to 591.74 HP from this wound. INSANE grants one quarter of that gain.
        client.wait(lambda: abs(client.probe()["health"] - 344.81) < .001, "quarter the carried gain", 5)
        carried = client.probe()["health"]
        injure(client, carried)
        pickup(client, 1)
        small = math.hypot(262.5, 375)
        client.wait(lambda: abs(client.probe()["health"] - small) < .001, "keep native first aid", 6)
        assert not client.probe()["health_packs"]
        after = other.probe()
        assert all(before[key] == after[key] for key in ("health", "health_packs"))
        # Stay out of the other injured operator’s next pickup volume.
        client.move(start["position"][:3])
        print(f"{client.name} carried {carried:.2f} HP, contact {small:.2f} HP, partner unchanged", flush=True)

    full_pouch(host, guest, 1)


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
        start_insane(host, mission, initial=mission == 0)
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


def leave(guest, unlimited):
    """Dropping the campaign must restore the guest's own settings."""
    guest.probe("stop")
    guest.wait(lambda: bool(guest.probe("rewards")["silver"]) == unlimited, "restore local reserves", 5)
    assert preferences(guest)["infinite_ammo_easy"] == unlimited


def reserve_gap(party, host):
    """A temporary network gap cannot turn the host's finite ammunition into unlimited reserves."""
    from campaign import ready
    from link import Link
    with Link(party.port) as link:
        guest = party.add("Guest", port=link.port, settings=settings(False))
        guest.join()
        ready(host, guest)
        guest.logged("gameplay: guest loadout level=3 finish=standard")
        assert preferences(guest)["infinite_ammo_easy"]
        for stream in ("npc", "down"):
            packets = link.filtered
            link.block = stream
            time.sleep(2.6)
            assert not guest.probe("rewards")["silver"]
            assert link.filtered > packets
            link.block = None
            before = sum(guest.probe("rewards")["ammo"])
            rounds = guest.probe()["rounds"]
            guest.key("Mouse1", .45)
            guest.wait(lambda: guest.probe()["rounds"] < rounds, "spend rounds after the gap", 3)
            guest.key("r")
            guest.wait(lambda: sum(guest.probe("rewards")["ammo"]) < before,
                       "spend finite reserves on reload", 6)
            guest.wait(lambda: guest.probe()["animation"] == 0, "complete reload", 6)
            time.sleep(1)
            print(f"Host reserves held through {stream} loss", flush=True)
        leave(guest, True)


def lean(host, guest):
    """The same two rays meet cover at centre and go past its edges when leaning."""
    from combat import equip
    assert host.call("enemy", action="freeze_all", enabled=True)["ok"]
    slot = guest.probe("lobby")["slot"]
    guest.move([201.18228, 18.74834, -7.23554])
    equip(guest, "BG1_AK1", 30)
    guest.wait(lambda: not guest.call("mission")["player"].get("switching", True), "draw the AK", 7)

    def state():
        return host.probe("locomotion", slot=slot)

    def view():
        return guest.probe("weapon_pose")["eye"]

    def stable():
        current = state()
        eye = current["view"]
        return abs(eye[0][1]) < .002 and math.dist(eye[3], view()[3]) < .01 and current["recovered"]

    def fire(eye):
        serial = state()["bullet"]["sequence"]
        guest.key("Mouse1", .068)
        host.wait(lambda: state()["bullet"]["sequence"] > serial, "fire on server", 4)
        bullet = state()["bullet"]
        assert math.dist(bullet["origin"][:3], eye[3]) < .012, (eye, bullet)
        time.sleep(.5)
        return bullet

    for key, yaw, sign in (("q", .306, -1), ("e", -.743, 1)):
        guest.look(yaw)
        with guest.holding("Mouse3"):
            guest.wait(lambda: guest.probe("weapon_pose")["aiming"] and stable(), "raise sights", 6)
            time.sleep(.3)
            start = state()
            wall = fire(start["view"])
            guest.look(yaw)
            time.sleep(.22)
            with guest.holding(key):
                host.wait(lambda: state()["view"][0][1] * sign > .145, f"resolve {key} on server", 3)
                host.wait(lambda: math.dist(state()["view"][3], view()[3]) < .01, "agree on eye", 2)
                player = state()
                assert math.dist(start["position"], player["position"]) < .01, player
                eye = player["view"]
                assert .41 < math.dist(eye[3], start["view"][3]) < .44 and abs(view()[0][1] - eye[0][1]) < .005, eye
                clear = fire(eye)
                assert math.dist(wall["direction"][:3], clear["direction"][:3]) < .015, (wall, clear)
                assert 0 < wall["reach"] < 9 and clear["reach"] > wall["reach"] + 3, (wall, clear)
                print(f"{key} server impact {wall['reach']:.2f} to {clear['reach']:.2f} m", flush=True)
            host.wait(stable, "release the offset on both players", 3)
            assert math.dist(start["view"][3], state()["view"][3]) < .01
        time.sleep(.2)


def dedicated(party, sights=False):
    """A dedicated campaign has no playing host. Its explicit starting weapon must still win."""
    server = party.add("Server", host=True, settings=settings(True),
                       rules={"role": "dedicated", "start_mode": "automatic", "level": 3,
                              "difficulty": 0, "m16a2": True})
    server.logged("multiplayer: dedicated 127.")
    guest = party.add("Guest", settings=settings(False))
    guest.join()
    guest.wait(lambda: guest.probe().get("control"), "enter the unattended campaign", 30)
    server.logged("gameplay: local loadout level=3 finish=standard m16a2=true unlimited=false")
    guest.logged("gameplay: guest loadout level=3 finish=standard m16a2=true unlimited=false")
    owner, visitor = (client.probe("rewards") for client in (server, guest))
    assert owner["settings"] == visitor["settings"] and len(visitor["settings"]) == 17
    assert owner["bonus"] and visitor["bonus"] and not visitor["silver"]
    assert preferences(guest)["infinite_ammo_easy"]
    if sights:
        from campaign import ready
        ready(server, guest)
        lean(server, guest)
    print("Guest followed the dedicated campaign and its starting weapon override", flush=True)


def seats(party, host):
    """Keep one guest playing while another leaves and a fresh connection claims the free seat."""
    from campaign import ready
    assert host.call("enemy", action="freeze_all", enabled=True)["ok"]

    def check(client):
        owner, visitor = (peer.probe("rewards") for peer in (host, client))
        assert owner["difficulty"] == 3 and len(owner["settings"]) == 17
        for field in ("level", "difficulty", "silver", "bonus", "settings"):
            assert visitor[field] == owner[field], (client.name, field, visitor[field], owner[field])
        client.logged("gameplay: guest loadout level=0 finish=insane", 5)
        client.logged("insane: weapon slots=3", 5)
        assert "no host loadout" not in client.lines()
        return client.probe("lobby")["slot"]

    first = party.add("First", settings=settings(False))
    staying = party.add("Staying", settings=settings(True))
    for client in (first, staying):
        client.join()
    for client in (first, staying):
        ready(host, client)
    host.wait(lambda: host.probe()["members"] == 7, "admit both guests", 6)
    vacated, occupied = check(first), check(staying)
    assert {vacated, occupied} == {1, 2}
    first.close()
    host.wait(lambda: host.probe()["members"] == (1 | (1 << occupied)), "free just the departed seat", 18)
    replacement = party.add("Replacement", settings=settings(False))
    replacement.join()
    ready(host, replacement)
    assert check(staying) == occupied and check(replacement) == vacated
    assert host.probe()["members"] == 7 and preferences(replacement)["infinite_ammo_insane"]
    print(f"Seat {vacated} reused, seat {occupied} stayed. All three players agreed on 17 weapons.", flush=True)


def run(party, case, host_profiles=None):
    from campaign import ready
    insane = case in ("insane", "incoming", "tactics", "encounters", "seats", "treatment")
    if case in ("dedicated", "dedicated-lean"):
        dedicated(party, case == "dedicated-lean")
        return
    if case == "checkpoint":
        from tivliz import checkpoint
        original = party.profiles
        party.profiles = host_profiles or original
        host = party.add("Host", host=True, settings=settings(False),
                         rules={"infinite_ammo": True, "m16a2": True, "exclusive_pickups": False})
        party.profiles = original
        host.boot()
        start_insane(host, 4)
        checkpoint(party, host, settings(True))
        return
    finite = case not in ("silver", "unlimited")
    local = settings(finite)
    local["golden_textures"] = case == "gold"
    local["silver_textures"] = case in ("silver", "silver-finite")
    original = party.profiles
    party.profiles = host_profiles or original
    # Keep the exposed guest alive for a whole magazine in the movement check.
    rules = {"enemy_damage": .25} if case == "tactics" else None
    host = party.add("Host", host=True, settings=None if case == "mismatch" else local, solo=case == "solo", rules=rules)
    party.profiles = original
    host.boot()
    time.sleep(3.5 if insane or case == "campaign" else 2)
    if case == "solo":
        assert not (host.root / "mods/bmultiplayer").exists()
        host.enter(3)
        host.logged("gameplay: local loadout level=3 finish=standard")
        assert not preferences(host)["infinite_ammo_easy"]
        print("Gameplay+ started a solo mission without a multiplayer mod", flush=True)
        return
    if case == "mismatch":
        guest = party.add("Guest", settings=settings(False))
        guest.boot()
        guest.wait(lambda: guest.probe("lobby").get("admission") == "DIFFERENT MODS",
                   "reject unlike mod lists", 12)
        assert "gameplay: guest loadout" not in guest.lines()
        print("Host rejected an unmatched installation", flush=True)
        return
    if case == "campaign":
        campaign(party, host)
        return
    if insane:
        start_insane(host, 0)
    else:
        host.enter(3)

    if case in ("tactics", "encounters"):
        host.wait(lambda: host.probe().get("control"), "finish the opening scene", 35)
        assert host.call("enemy", action="freeze_all", enabled=True)["ok"]
    if case == "seats":
        seats(party, host)
        return
    if case == "reserve-gap":
        reserve_gap(party, host)
        return

    guest = party.add("Guest", settings=settings(not finite))
    guest.join()
    ready(host, guest)
    if case == "encounters":
        encounters(host, guest)
        return
    if case == "tactics":
        tactics(host, guest)
        return
    if case == "lean":
        lean(host, guest)
        return
    left, right = (client.probe("rewards") for client in (host, guest))
    assert len(left["settings"]) == len(right["settings"]) == 17
    for field in ("level", "difficulty", "bonus", "silver", "weapon", "settings"):
        assert left[field] == right[field], (field, left[field], right[field])
    assert bool(right["silver"]) == (not finite)
    finish_name = {"finite": "standard", "unlimited": "standard", "silver-finite": "silver", "incoming": "insane", "treatment": "insane"}.get(case, case)
    for role, client in (("local", host), ("guest", guest)):
        client.logged(f"gameplay: {role} loadout level={left['level']} finish={finish_name}", 5)
        assert "no host loadout" not in client.lines()
    for key, value in settings(not finite).items():
        assert preferences(guest)[key] == value
    if insane:
        assert left["difficulty"] == 3
        for client in (host, guest):
            client.logged("insane: weapon slots=3", 5)
        guest.logged("recording=true", 5)
        assert [row[1] for row in right["settings"]][14:16] == [15, 110]
        if case == "incoming":
            incoming(host, guest)
        elif case == "treatment":
            treatment(host, guest)
        else:
            arsenal(host, guest)
        finish(host, guest)
    elif case == "gold":
        assert right["settings"][14][1] == 15, "Gold requires a host profile with all eight INSANE missions complete"
        guest.key("Mouse1", .6)
        guest.key("r")
        guest.wait(lambda: sum(guest.probe("rewards")["ammo"]) < sum(right["ammo"]), "spend the host's finite reserves", 7)
    else:
        assert right["settings"][14][1] == 12
    if not insane:
        leave(guest, finite)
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
    difficulties = ("easy", "normal", "hard", "black-ops")
    parser.add_argument("--difficulty-focus", choices=difficulties, default="black-ops", help="initially selected difficulty in this profile")
    parser.add_argument("--case", choices=("solo", "finite", "gold", "silver", "insane", "incoming", "tactics", "encounters", "treatment", "mismatch",
                                           "campaign", "checkpoint", "seats", "reserve-gap", "dedicated", "lean", "dedicated-lean", "silver-finite", "unlimited"), required=True)
    args = parser.parse_args()
    if not __debug__:
        parser.error("run with Python assertions enabled")
    sys.path.insert(0, str(args.multiplayer.resolve() / "tests/coop"))
    from party import Client, Party

    class GameplayClient(Client):
        """Seed isolated settings before BLACK boots. Never write into the source profile."""

        def prepare(self, host, lobby, port, bindings, rules=None):
            super().prepare(host, lobby, port, bindings, rules)
            if self.settings is not None:
                path = self.root / "mods/data/gameplay-enhancements/settings.json"
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(json.dumps({"gameplay-enhancements": self.settings}))

    class GameplayParty(Party):
        """Choose each process's mod set independently of the campaign test harness."""

        def add(self, name, host=False, settings=None, port=None, solo=False, rules=None):
            self.check_stop()
            client = GameplayClient(self, name)
            client.settings = settings
            self.clients.append(client)
            packages = self.manifests
            try:
                self.manifests = {} if solo else packages.copy()
                if settings is not None:
                    manifest = self.folder / "gameplay-enhancements/mod.json"
                    self.manifests["gameplay-enhancements"] = json.loads(manifest.read_text())
                client.start(host, solo, self.port if port is None else port, self.disc, None, rules, False)
            finally:
                self.manifests = packages
            return client

    runner = args.runner.resolve()
    disc = (args.game or runner / "run/game.iso").resolve()
    profiles = (args.profiles or runner / "run/storage").resolve()
    with tempfile.TemporaryDirectory(prefix="gameplay-guest-") as directory:
        with GameplayParty(Path(directory), runner, args.mods.resolve(), disc, profiles) as party:
            party.difficulty_focus = difficulties.index(args.difficulty_focus)
            run(party, args.case, args.host_profiles.resolve() if args.host_profiles else None)


if __name__ == "__main__":
    main()
