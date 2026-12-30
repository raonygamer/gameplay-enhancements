"""Live INSANE checkpoint, guest loadout and rapid launcher regressions."""

import math
import time

from combat import launch_counts
from progression import page
from travel import LEVELS, centre, enter, pose, settled, triggers


LEVEL = 4
RPG, GLOCK, M16A2 = 6, 14, 16
BODYGUARDS = 0x72AE45098D0FD0F6  # Eliminate Valencio's bodyguards in the final room.


def held(client):
    return client.probe("rewards").get("weapon", -1)


def cycle(client):
    """Exercise the same selection input as a human guest."""
    previous = held(client)
    client.key("e", .18)
    client.wait(lambda: held(client) not in (-1, previous) and not client.probe()["animation"]
                and not client.probe("inventory")["state"], "raise next weapon", 5)
    return held(client)


def take_launcher(client):
    """Collect the placed RPG while retaining both starting guns."""
    start = client.probe()["position"][:3]
    launcher = next(item for item in client.probe("inventory")["items"]
                    if item["kind"] == 2 and item["variant"] == RPG and item["key"])
    x, y, z = launcher["position"][:3]
    client.move([x, y - .12, z - .62])
    client.wait(lambda: client.probe("inventory").get("nearest") == launcher["index"], "approach RPG", 5)
    time.sleep(.8)
    client.key("f", .84)
    client.wait(lambda: held(client) == RPG and not client.probe()["animation"], "equip RPG", 8)
    client.move(start)


def enter_final_room(players):
    """Cross the actual gates. Spread four bodies along the wide axis of each volume."""
    host = players[0]
    last = LEVELS[LEVEL]
    for unit in range(host.probe()["unit"], last):
        if not pose(host)["next"]:
            enter(host, 1, unit)
        for client in players:
            client.wait(lambda: pose(client)["next"] and not client.probe()["transition"], "load adjacent unit", 16)
        door = next((row for row in triggers(host).values()
                     if row["operation"] == 2 and row["unit"] == unit + 1), None)
        if not door:
            assert unit + 1 == last
            break  # Tivliz keeps units six and seven resident together.
        axis = max((0, 2), key=lambda i: door["half"][i])
        for _ in range(8):
            if host.probe()["unit"] != unit:
                break
            for client, fraction in zip(players, (-.35, .32, -.71, .79), strict=True):
                if host.probe()["unit"] != unit:
                    break
                if pose(client)["waiting"] != unit + 1:
                    point = centre(door)
                    offset = fraction * min(door["half"][axis], 1.36)
                    for i in (0, 2):
                        point[i] += offset * door["inverse"][i][axis]
                    client.move(point)
                    time.sleep(.31)
            time.sleep(.64)
        for client in players:
            client.wait(lambda: settled(client, unit + 1), f"cross to unit {unit + 1}", 12)
    for client in players:
        assert any(slot["unit"] == last and slot["active"] for slot in client.probe()["units"])
    host.move(centre(triggers(host, True)[BODYGUARDS]), -math.pi / 2)
    time.sleep(.6)
    for index, client in enumerate(players):
        client.move([-391.8, -2.84, -9.55 - index * 1.55], -math.pi / 2)
    time.sleep(1)


def retry(players):
    """Wait for BLACK's failure page and let its checkpoint loader restore the party."""
    host = players[0]
    before = pose(host)["load"]
    for client in reversed(players):
        client.probe("down")
        time.sleep(.24)
    for client in players:
        client.wait(lambda: client.probe()["failed"] and page(client) == "MissionFailed", "open failure menu", 18)
    time.sleep(4.6)
    host.key("Return")
    host.wait(lambda: pose(host)["load"] != before and host.probe()["control"], "continue checkpoint", 52)
    assert host.call("enemy", action="freeze_all", enabled=True)["ok"]
    assert host.call("player", action="invulnerable", enabled=True)["ok"]
    for client in players:
        client.wait(lambda: len(client.probe()["players"]) == len(players) and settled(client, host.probe()["unit"])
                    and not page(client), "bring everyone through checkpoint", 35)
    time.sleep(2)


def loadout(host, client):
    """Compare magazines by weapon, independent of slot or record enumeration order."""
    seat = client.probe("lobby")["slot"]
    authority = sorted(row[:2] for row in host.probe("balance", slot=seat)["slots"])
    carried = sorted(row for row in client.probe("inventory")["slots"] if row[0] >= 0)
    assert carried == authority and [gun for gun, _ in carried] == [RPG, GLOCK, M16A2], (client.name, carried, authority)
    return dict(carried)


def fire(host, client):
    """Fire as soon as BLACK permits it. Waiting for the server gate here would hide the bug."""
    gun = held(client)
    seat = client.probe("lobby")["slot"]
    client.look(-math.pi / 2, .23)
    for _ in range(4 if gun == RPG else 1):
        client.wait(lambda: not client.probe()["animation"] and client.probe()["rounds"] > 0,
                    "finish local firing take", 8)
        if gun == RPG:
            before = launch_counts(host, client)["rockets"]
        else:
            before = loadout(host, client)[gun]
        client.key("Mouse1", .16)
        if gun == RPG:
            host.wait(lambda: launch_counts(host, client)["rockets"] == before + 1, "accept one rocket", 1)
        else:
            host.wait(lambda: dict(row[:2] for row in host.probe("balance", slot=seat)["slots"])[gun] < before,
                      "charge the server magazine", 1)


def checkpoint(party, host, settings):
    """Rotate the RPG, M16A2 and Glock between three guests across consecutive squad wipes."""
    assert host.probe("rewards")["level"] == LEVEL
    assert host.call("enemy", action="freeze_all", enabled=True)["ok"]
    guests = [party.add(name, settings=settings) for name in ("One", "Two", "Three")]
    players = [host, *guests]
    for client in guests:
        client.join()
        client.logged("gameplay: guest loadout level=4 finish=insane", 8)
    for client in players:
        client.wait(lambda: len(client.probe()["players"]) == len(players) and settled(client, 1), "fill room", 24)
    for count, client in enumerate(guests):
        take_launcher(client)
        for _ in range(count):
            cycle(client)
        loadout(host, client)
    enter_final_room(players)
    for attempt in range(3):
        retry(players)
        for client in guests:
            loadout(host, client)
        enter_final_room(players)
        for client in guests:
            if not attempt:
                first = held(client)
                order = [cycle(client) for _ in range(3)]
                assert order[-1] == first and len(set(order)) == 3, (client.name, order)
            else:
                cycle(client)
            loadout(host, client)
        assert {held(c) for c in guests} == {GLOCK, M16A2, RPG}
        for client in guests:
            fire(host, client)
        time.sleep(4)
        for client in guests:
            loadout(host, client)
        print(f"Tivliz retry {attempt + 1}: three intact guest loadouts, four rockets and both magazines verified",
              flush=True)
