# U02.8 Legendary Warriors integration

The integration branch was created at `985159ec12a1273ed06d72a4b9bf01b50b43e3e7`, with verified parent `0b1e36cf9f3b7ddeb15a4debb8b88a17aab7becd`. Rules were checked against the locally supplied v2.4 volumes, including TT-15-1, OT-11-5 and amendments 103–105. This is a partial production integration. Live elevation remains disabled pending authoritative roster and reservation enforcement across all troop transactions.

## Implemented and reviewed

- The battle manager records actual personal kills once per victim, preserving side, pre-existing marker and the victim's artifact mask. Authoritative direct damage from existing unique abilities and triggered retaliation paths now contributes to the same ledger. Traps and persistent hazards stay outside personal credit. The portable deed model covers eight titles, while canonical Charge impacts, all secondary and reaction attack forms, and complete multi-phase siege scoring still need their underlying combat integrations.
- Beast identification uses the four canonical IDs. The exported local FighterTable contains 123 rows and no canonical Beast ID rows. The Human `Armored Griffon` and Elf `AncientEnt` are recognized as explicit creature aliases. Orc `Hydra` and Dwarf `Crystal Beast` are different species. The Cave Troll and Minotaur remain canonical roster content gaps.
- Settlement reconciles artifact custody and retreat destination before showing deed notices. The Relic Hunter notice requires the actual fighter still to hold an artifact carried by the victim. An item in the army's general loot is insufficient.
- The record settlement API validates unique names, records individual engagement history with kills, deeds and survival, and rejects replayed sessions. The save validator checks engagement references and ownership of active reservations. Elimination and abandonment archive existing records and clear pending candidate decisions. The portable and Unreal fixtures exercise this data independently of campaign gameplay.
- The native campaign HUD adds a read-only Hall of Legends with localized holding lookup, active and fallen records, fighter portraits in gold frames, earned titles, reservations and recent history. The campaign can show the empty hall from either seat. There is no live naming or elevation prompt, map marker placement or tactical Legend badge in this revision.

## Outstanding production transactions

| Transaction | Requirement before enabling promotion |
| --- | --- |
| Battle preparation and deployment | Declare attacking Legends separately from the locked company. Reserve uncommitted Costs, require stationed defenders by original profile and GUID, and preserve their actual pool. |
| Movement and occupation | Apply the portable whole-Cost checks inside the same authority transaction as attack, Fortification, ordinary or ocean transport and retreat. No path may spend reserved points as ordinary troops. |
| Garrison and sea casualties | Charge whole-fighter deaths to the actual pool. Apply the 10-point cap and legal displacement. When ocean attrition reaches Legends, preserve the owner’s casualty choice and exact point loss. |
| Settlement and recovery | Complete whole-fighter ledger, artifact custody and retreats. Open a one-use decision for each eligible seat before recovery. Use the same legal RPC for AI and humans and provide a disconnect resolution path. |
| Save, restore and presentation | Round-trip a pending decision through a real quit and relaunch. Resolve naming and declining independently on both seats. Verify populated Hall, markers, tactical labels, AI and fresh-match cleanup. |

The existing combat engine does not implement the complete canonical two-phase siege or all canonical Charge, reaction and secondary attack mechanics. Titles remain cosmetic. This integration grants no points, actions, combat bonuses or immediate healing.

## Executed validation

| Check | Result |
| --- | --- |
| UE 5.5.4 Unreal Header Tool, SkaldEditor and Skald Win64 Development | Passed. UHT ran with warnings as errors. XGE ran locally with its existing license warning. |
| Unreal automation | 93 passed, 0 failed, 0 skipped. Includes `Skald.Campaign.LegendaryWarriors.Records` and `.Attribution`. |
| Portable C++ | 15 suites passed under MSVC C++17 `/W4 /WX`. The Legendary suite exercises all eight deed masks, repeated profiles, over-cap selection, repeat settlement, marker reuse, garrison displacement and abstract loss. |
| Python and Blueprints | 23 Python tests passed. The commandlet checked 19 Blueprints in memory and exited 0. |
| Original Argoth camera regression | `NetworkMatch-r4rykvgi` at 1600×900 and `NetworkMatch-9kdt_evb` at 2560×1080 with reversed campaign choices and 35 ms latency, 1% loss and 5 ms jitter. Both passed all 15 checkpoints. The inspected host and guest images showed forest geometry through waiting, dice and handoff, and the restored campaign map. Some fighters were partly obscured by foliage. |
| Populated Hall presentation | `NetworkMatch-zhhxc354` at 1600×900 and `NetworkMatch-wu9g03cy` at 2560×1080 with reversed choices and the same emulation. Both peers opened and dismissed the native panel and all 15 checkpoints passed in each run. Both resolutions were visually inspected on both peers. The fixture supplied one pre-existing archived record per seat to exercise portraits, titles, location and history, without allocating any active troop reservations. |
| Normal natural multiplayer chain | `NetworkMatch-ligb0v8p` completed the natural revolt and neutral battle with network emulation. The neutral assault ended in defeat with zero attacking survivors, so the required onward conquest never started and the ChainOrder checkpoint timed out. |
| Reversed natural multiplayer | `NetworkMatch-bf1bds97` completed a natural revolt at 2560×1080 with network emulation. The host credited two distinct Orc Axe fighters for kills against revolutionary Dwarf Axe fighters. The following neutral battle hit the existing driver watchdog in round 8 after no combat since round 4. This is insufficient to certify complete natural progression. |

The Hall check accepts `--tabletop --observe-sync --capture-dice --camera-check --legend-hall-check` in `Scripts/test_network_match.py`. Use `--dice-resolution 1600x900` or `--dice-resolution 2560x1080`. After correcting the singular battle-history label, both Win64 targets and all 93 Unreal tests passed again. `NetworkMatch-daz3qud8` reran the 1600×900 Hall and camera check and passed all 15 checkpoints. The paired renders and raw logs are local under `Saved/Diagnostics`. See [text evidence](Diagnostics/U028-ValidationEvidence.txt).
