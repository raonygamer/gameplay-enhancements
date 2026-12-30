# INSANE encounters

This guide gives away enemy positions. The [plan](../src/encounters/EncounterPlan.cpp) adds up to 38 defenders across 19 units in eight missions. Each takes a single post on an existing approach. A rifleman can hold the far side of a crossing while the original patrol moves. A shotgunner can defend a bend that a player can check from cover. The plan adds no grenade volleys, recurring waves, damage multipliers or objective requirements.

## Reading the survey

The USA campaign contains 42 units with 18,222 script objects and 1,279 enemy entrances. An entrance is a record that can create a soldier. Its activation, delay and repeat count determine how many actually arrive. The unit column gives the disc level and one-based unit number. Naszran Town is level 05 on disc.

Of 1,325 area triggers, 879 start armed, have outputs and use the normal mode and action. The **Areas** column counts the 471 of these with a path to an enemy entrance, either directly or through a counter, timer or relay. Several areas can feed the same fight. A path through a counter may need additional inputs before the original wave begins.

**Added** counts only the new posts. Veblensk also keeps its upper-window WA2000 and [four museum attackers](../include/gameplay/encounters/Museum.hpp). Their breach timer, original assault orders, staggered arrivals and keys are separate from this count.

| Unit | Mission | Objects | Entrances | Areas | Added | Decision |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| 00-01 | Veblensk City Street | 857 | 73 | 28 | 2 | Two street corners. Leave the initial patrol and the museum’s objective chain intact. |
| 01-01 | Treneska Border Crossing | 1319 | 52 | 22 | 2 | Stagger the two approaches to the checkpoint. |
| 01-02 | Treneska Border Crossing | 56 | 5 | 2 | 0 | Keep room for the patrol at the unit boundary. |
| 01-03 | Treneska Border Crossing | 1008 | 42 | 12 | 0 | A collision wall at the canal exit blocked the return shot. |
| 01-04 | Treneska Border Crossing | 42 | 2 | 2 | 0 | Keep the two original guards between fights. |
| 01-05 | Treneska Border Crossing | 1225 | 39 | 9 | 0 | The farm counterattack returns to ground the player already crossed. |
| 05-01 | Naszran Town | 779 | 29 | 7 | 1 | Cover the far side of the first street. |
| 05-02 | Naszran Town | 61 | 4 | 2 | 0 | Preserve the brief four-man fight between streets. |
| 05-03 | Naszran Town | 651 | 44 | 15 | 1 | Contest the square before the sniper defence. |
| 05-04 | Naszran Town | 86 | 5 | 2 | 0 | Keep the original five-man transition. |
| 05-05 | Naszran Town | 694 | 35 | 14 | 1 | Use the bend to break sight before the next alley. |
| 05-06 | Naszran Town | 41 | 3 | 2 | 0 | Leave a short break before the tunnel section. |
| 05-07 | Naszran Town | 816 | 59 | 15 | 2 | Separate the tomb and tunnel approaches. |
| 03-01 | Naszran Foundry | 584 | 55 | 19 | 1 | Watch an exit from the minefield, away from its entrance. |
| 03-02 | Naszran Foundry | 35 | 0 | 0 | 0 | No enemy entrances. |
| 03-03 | Naszran Foundry | 976 | 79 | 33 | 2 | Split the yard entrance and the crossing into two fights. |
| 03-04 | Naszran Foundry | 44 | 2 | 2 | 0 | Keep the two guards at the objective hand-off. |
| 03-05 | Naszran Foundry | 571 | 52 | 12 | 2 | Cover separate aisles on the factory floor. |
| 04-01 | Tivliz Asylum | 667 | 44 | 16 | 2 | Protect the road and the turn into the building. |
| 04-02 | Tivliz Asylum | 32 | 0 | 0 | 0 | No enemy entrances. |
| 04-03 | Tivliz Asylum | 575 | 51 | 17 | 2 | Guard the upper floor and the landing on separate approaches. |
| 04-04 | Tivliz Asylum | 18 | 0 | 0 | 0 | No enemy entrances. |
| 04-05 | Tivliz Asylum | 226 | 6 | 1 | 0 | Scenery blocked the return shot from the approach. |
| 04-06 | Tivliz Asylum | 36 | 1 | 1 | 0 | Keep the single guard before the bodyguard objective. |
| 04-07 | Tivliz Asylum | 328 | 25 | 9 | 0 | A player could glimpse the proposed post from the edge of the gallery trigger. |
| 06-01 | Vratska Dockyard | 983 | 68 | 43 | 4 | Spread four positions over the long approach, at different elevations. |
| 06-02 | Vratska Dockyard | 53 | 2 | 1 | 0 | Keep the two original guards between sections. |
| 06-03 | Vratska Dockyard | 663 | 43 | 5 | 1 | Guard the first corner without reinforcing the ambush itself. |
| 06-04 | Vratska Dockyard | 42 | 0 | 0 | 0 | No enemy entrances. |
| 06-05 | Vratska Dockyard | 726 | 46 | 14 | 2 | Keep a gap between the yard entrance and the last crossing. |
| 06-06 | Vratska Dockyard | 38 | 0 | 0 | 0 | No enemy entrances. |
| 06-07 | Vratska Dockyard | 82 | 0 | 0 | 0 | Keep the rendezvous clear. |
| 07-01 | Graznei Bridge | 638 | 63 | 40 | 2 | Cover two separate sections of the road. |
| 07-02 | Graznei Bridge | 48 | 3 | 3 | 0 | Keep space for the three original guards. |
| 07-03 | Graznei Bridge | 840 | 88 | 45 | 2 | Separate the lower deck from the climb to the doors. |
| 08-01 | Spetriniv Gulag | 827 | 104 | 37 | 3 | Keep the yard, sunken lane and landing distinct. |
| 08-02 | Spetriniv Gulag | 23 | 1 | 0 | 0 | Keep the single guard on the transition. |
| 08-03 | Spetriniv Gulag | 337 | 23 | 4 | 2 | Cover two turns on the descent. |
| 08-04 | Spetriniv Gulag | 55 | 5 | 3 | 0 | Leave the underground entrance to its original group. |
| 08-05 | Spetriniv Gulag | 517 | 76 | 32 | 4 | Space the cell block and tunnel defences along the descent. |
| 08-06 | Spetriniv Gulag | 21 | 1 | 1 | 0 | Keep the single guard before the final unit. |
| 08-07 | Spetriniv Gulag | 602 | 49 | 1 | 0 | The sole qualifying area enters from the adjoining unit. Leave the finale untouched. |

## Positions and lines of fire

**Area** is the zero-based object index in the original unit. The mod looks it up by key so other edits can change table sizes. **Post** is the local ID used in the debug log. **Range** is the horizontal distance from one sampled point where the player can see and shoot the defender. **Turn** is the angle between the approach to that point from the sampled trigger crossing and the line from there to the post. It describes one route through the scenery. Other routes, moving AI and destructible cover can change where the first shot is possible.

| Unit | Post | Area | Position | Weapon | Range | Turn |
| --- | ---: | ---: | --- | --- | ---: | ---: |
| 00-01 | 1 | 262 | The street corner beyond the upper window | Uzi | 18.3 m | 16° |
| 00-01 | 2 | 426 | The pavement on the last approach | G36C | 17.8 m | 45° |
| 01-01 | 1 | 656 | The first checkpoint hut | Uzi | 19.4 m | 20° |
| 01-01 | 2 | 703 | The far end of the checkpoint compound | SPAS-12 | 14.3 m | 50° |
| 05-01 | 1 | 288 | The first house across the street | Uzi | 16.7 m | 57° |
| 05-03 | 1 | 438 | The opposite side of the square | G36C | 20.5 m | 19° |
| 05-05 | 1 | 7 | The bend at the mud wall | SPAS-12 | 10.8 m | 25° |
| 05-07 | 1 | 496 | The far wall outside the tomb | G36C | 25.3 m | 59° |
| 05-07 | 2 | 577 | The tunnel approach | Uzi | 13.3 m | 30° |
| 03-01 | 1 | 9 | The scree below the minefield | P90 | 28.0 m | 40° |
| 03-03 | 1 | 374 | The block wall at the yard entrance | P90 | 22.9 m | 20° |
| 03-03 | 2 | 697 | The factory girder crossing | SPAS-12 | 17.1 m | 32° |
| 03-05 | 1 | 59 | The first furnace aisle | P90 | 10.2 m | 15° |
| 03-05 | 2 | 468 | The lower machinery aisle | G36C | 17.9 m | 29° |
| 04-01 | 1 | 332 | The road past the wrecked APC | G36C | 22.5 m | 22° |
| 04-01 | 2 | 266 | The last turn before the entrance | Uzi | 10.9 m | 9° |
| 04-03 | 1 | 231 | The upper level of the atrium | Uzi | 15.9 m | 48° |
| 04-03 | 2 | 464 | The plaster stair landing | SPAS-12 | 11.1 m | 22° |
| 06-01 | 1 | 432 | The raised end of the loading shed | G36C | 11.4 m | 8° |
| 06-01 | 2 | 213 | The container lane to the dry dock | AK-47 | 19.3 m | 27° |
| 06-01 | 3 | 269 | The upper warehouse passage | Uzi | 13.4 m | 13° |
| 06-01 | 4 | 513 | The cobbled lane by the ship | Uzi | 13.7 m | 16° |
| 06-03 | 1 | 268 | The first brick corner | Remington 870 | 20.2 m | 52° |
| 06-05 | 1 | 561 | The opening at the rail yard | Uzi | 20.7 m | 35° |
| 06-05 | 2 | 286 | The last wagon crossing | Remington 870 | 10.3 m | 44° |
| 07-01 | 1 | 112 | The lane behind the roadblock | Uzi | 13.4 m | 15° |
| 07-01 | 2 | 199 | The lane by the far bridge pier | G36C | 19.9 m | 20° |
| 07-03 | 1 | 73 | The lower access deck | G36C | 19.2 m | 14° |
| 07-03 | 2 | 319 | The road at the last ramp | Remington 870 | 14.3 m | 47° |
| 08-01 | 1 | 535 | The first yard recess | MAC-10 | 15.9 m | 45° |
| 08-01 | 2 | 297 | The corner of the sunken lane | Uzi | 10.6 m | 22° |
| 08-01 | 3 | 414 | The upstairs timber landing | Remington 870 | 12.9 m | 23° |
| 08-03 | 1 | 1 | The first turn at the bottom of the stairs | Remington 870 | 12.4 m | 40° |
| 08-03 | 2 | 32 | The bend into the secure wing | Uzi | 12.2 m | 39° |
| 08-05 | 1 | 62 | The far corner of the cell block | Uzi | 20.6 m | 34° |
| 08-05 | 2 | 143 | The first bend in the brick tunnel | MP5 | 11.8 m | 45° |
| 08-05 | 3 | 145 | The side of the limestone passage | MAC-10 | 17.1 m | 40° |
| 08-05 | 4 | 187 | The timber platform at the next descent | Uzi | 22.6 m | 33° |

## Selection and activation

1. Check the physical floor against the visible surface, sample support around the feet and check headroom, lateral clearance and a short connection to nearby movement space. Keep the post over 2.45 m from original enemy starts.
2. Sample grounded positions across the oriented trigger and just outside it, down to 16 cm spacing. Test standing and crouched views against collision and opaque scenery. Check a later return shot at several heights and across a side step, including prop geometry. These samples screen out exposed entrances and one-way firing slits. They do not cover every possible camera position.
3. At load time, [EncounterDirector](../src/encounters/EncounterDirector.cpp) checks the resident body and weapon resources. The plan verifies the original area, one of its outputs and the infantry template. It submits one batch of holds, entrances and extra outputs to bFoundry’s shared unit editor. Each defender uses a separate 3–5 m hold. The template’s patrol routes, targets, grenades and death outputs stay with the original actors. An edit conflict leaves the existing script intact.
4. On activation the authority checks the loaded unit, free character and AI slots, nearby actors and sight lines. The player must still be on the approach side, at least 10 m away, with solid scenery screening the arrival. In co-op the host checks each admitted guest’s simulated view, including lean. The guard skips an arrival if a guest’s view is unavailable. It checks allied NPCs for occupied space only. If any check fails, the game consumes the optional arrival. It cannot appear later as the player clears the room.
5. Every peer uses the same level, unit and post numbers for the entrance and hold keys. The campaign provider replicates admitted soldiers. BLACK owns their orders, movement and weapons. A checkpoint can reactivate the same script. When a cached unit switches into or out of INSANE, Gameplay+ asks bFoundry to prepare a fresh file for every contributor. This matters even on Black Ops because both modes use the same native difficulty number. The editor retires additions when BLACK evicts the file.

## Verification

Run the `gameplay-encounters`, `gameplay-museum` and `gameplay-campaign-session` CTests from a bRunner test build. The script tests check coverage, key uniqueness, native outputs, independent orders, composition with an earlier subscriber, rejected edits and the window and museum rules. The campaign test checks which views belong to a particular host, connection and load, including on a dedicated server.

The USA survey used controlled in-game checks at all 42 units. Each of the 38 posts was triggered separately with AI movement frozen. The checks compared the soldier’s native key, held weapon, settled position and remaining count to the plan. Separate collision queries checked the approach and return shot. These checks cover the sampled routes. They leave the timing of a moving firefight to playtesting.

For a live check, start INSANE with bRunner’s debug service enabled. The log lists the prepared unit, load number and post count. Cross a listed area and check for one arrival or a skip reason. Compare the soldier’s key and weapon with the plan, step out and back, and check the count again. Retry the checkpoint, then start an ordinary Black Ops run to check that the additions stay scoped to INSANE. The `encounters` case in [session.py](../tests/session.py) compares one defender on both machines and tests a second approach with the guest already ahead.
