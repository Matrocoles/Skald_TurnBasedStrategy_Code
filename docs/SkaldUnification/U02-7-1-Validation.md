# U02.7.1 ? Retreat, defeat and survival

## Integration and rule authority

Integrated `e10f7ab7c540fc01ed07e1fe4ec850c4e7ed3f67` over exact parent `6c7542f3fe4fd0f7d537734afe9e574c7ec467f1` by fast forward into `codex/skald-u0271-withdrawal-integrated`. The preceding working tree had 475 local paths and the existing compact HUD stash. The illustrated local Fate PNG retains SHA-256 `f9e85b1bfe8a682538e72fccb4df3640159428d0569f83fb97495f86bf4ae51c`.

Volume II ??7.4?7.7, 8.1?8.4, 9.4 and 11 govern the implementation. A fighter must reach any of the four board edges, be standing and unengaged, and spend one of its actions to withdraw. Opposing defenders use a single selected adjacent friendly destination, subject to whole-cost sea capacity. External capital defenders, immobile garrisons, revolutionary attackers and neutral defenders cannot withdraw under the respective rules. Attackers return to origin or the returning ocean fleet and retain individual wounds and legal artifact custody. Defender returns are fully healed campaign points. A failed assault cannot award occupation to withdrawn attackers.

## Local corrections

- Corrected UBT first-header ordering in FighterPawn and GridBattleManager and declaration order of the compact HUD visibility check.
- The withdrawal button now checks full breakaway eligibility, knockdown, movement and queued attacks and gives relevant instructions.
- Shortened the preparation route caption after observing awkward wrapping at 1600?900, with a tooltip explaining the distinction between pre-battle retreat and in-battle exit.
- Extended the existing real-command network driver with optional `--withdrawal` after the natural revolt and populated-neutral-conquest path. The third battle selects a defender destination through Prepare for Battle, requests an edge exit on both sides, and submits a duplicate request. It records stable identities, positions, costs, raw recovery and actual return state. Defeat is a valid conclusion in this scenario. The original conquest verifier remains in place for non-withdrawal runs.
- Added an Unreal fixture with the actual grid, active fighter, authority and removal path at all four edges. The fixture tests inactive/enemy/inner-cell/engaged/knocked-down/exhausted/revolutionary restrictions, capacity, capital and neutral restrictions, duplicate rejection, artifact preservation, occupied-cell removal and complete attacker evacuation. The first fixture run expected the battle-end broadcast immediately. It now waits for the established presentation timer, without changing game timing.
- Extended Maritime's isolated on-disk save test with reversed ferry endpoints, living returning fighter, artifact custody, pending Field Physicians and malformed manifest rejection. The standalone verifier now compares both new fighter flags and supports separate post-withdrawal slots. Python trace tests require matching actual return records, selected retreat destination and whole-cost losses.

## Validation

| Check | Result |
|---|---|
| Initial UHT | 25 generated files, passed |
| Initial C++ integration | Failed on two header-order violations and undeclared HUD helper, fixed |
| SkaldEditor Development | Passed after correction |
| Full Unreal suite | 91 passed (61 clean, 30 with warnings), 0 failed, 0 skipped in `NetworkMatch-lfri7q6e` |
| Skald.Campaign.Warband.RecoveryAndMarch | Included in passing suite |
| Skald.Battle.Withdrawal.WholeFighterAndEdge | Passed in final suite |
| Maritime returning wounded fleet save | Passed within Maritime save fixture |
| Portable C++ | 12 passed using MSVC C++17 /W4 /WX |
| Python | 23 passed |
| Blueprint compilation | Final U0271Blueprints-final.log: 19 checked in memory, exit zero, zero commandlet errors/warnings, no packages saved; Python does not expose individual compiler status |
| Skald Win64 Development | Final build and link passed (U0271-GameBuild-publish.log, exit zero). |

## Normal network attempt

`NetworkMatch-fk76zt3u`, normal choices, Fate 16, DX12 offscreen 1600?900, 35 ms latency, 1% loss, 5 ms jitter. The revolt resolved and the populated neutral conquest captured 12 of 17 committed points, five attacking points lost. The next legal attack committed 10 of the surviving 12 points. The defender cycled to Direford (site 4) from three offered routes. A whole one-point defender exited at X=47,Y=3, and a two-point attacker exited at X=0,Y=47. The server logged exactly one successful exit per side. The following natural battle ended in attacker defeat, with eight committed points lost, two returned and the two held occupation points remaining. Both host and client returned to the source with four points and an opposing target with two points. The original driver continued waiting for conquest, so the overall run was classified **execution budget exceeded**, despite actual completed combat and matching return. The completion check was corrected to verify legitimate defeat as well as victory.

## Rendered findings

The 1600?900 host and client briefing and exit controls were captured. The defending route selection was readable but wrapped the final capacity and change symbols, prompting the shorter caption. The host exit view showed one action, a valid three-point capacity and the gold Withdraw command alongside Rallying Shot without overlap. Both battle and Warbands frames retain the existing palette and Fate title. A two-instance GPU memory warning remains visible. No rendering or engine settings were changed.

## Remaining checks and evidence

Raw logs and screenshots remain under Saved/Diagnostics. Text evidence is published separately. Completed live follow-up checks are recorded below. No source outside the approved integration scope or binary assets will be published.

## Completed live follow-up runs

- **Reversed choices, Fate 30, ultrawide DX12 offscreen with 35 ms/1%/5 ms:** passed `NetworkMatch-f9nbi66_`. Three natural battles; 73 common authoritative dice results (27 in third). The chain captured 12 points, held two, and committed ten. One 1-point defender chose Grimrest (site 5), one 2-point attacker returned to Skarlstorm (site 3), two attacking points died and six occupied Direford (site 4). The returned fighter's identity and 13/17 HP persisted exactly, with no recovery roll because he took no new damage during the third battle. The next damaged surviving fighter received a D10 of 5. The captured Pendant remained with a living occupying fighter. Both withdrawal widgets were clicked, duplicate commands sent, and authority recorded exactly one exit per side. Both peers agreed on the identity, casualty and public state.
- **Normal choices, Fate 16, 1600?900 DX12 offscreen, same packet emulation:** passed `NetworkMatch-a63t2tta`. Three natural battles, 53 common dice outcomes (11 in third). The attacker captured 12 points, held two, committed ten; two returned, zero died and eight occupied Direford. One defender withdrew to Lakehold (site 6), two points died. The third battle produced a pending Physicians choice and the driver declined. Both peers agreed on all roster entries, location and counts. The actual result panels showed local Victory and Defeat, identical casualties and correct returning sites. The first normal attempt independently established actual defeat and permanent casualties.
- **Pending Field Physicians snapshot:** `ArtifactStandalone-f1y952ug`, passed save and cold relaunch, both processes exit zero. Actual earlier natural battle save was used.
- **Wounded attacker returning to origin:** `ArtifactStandalone-9kbjq9gv`, passed save and cold relaunch using the actual reverse-match withdrawal snapshot. Both processes compared all individual fields, including the new AtSea and Withdrew flags, and exited zero.
- **Returning ocean fleet:** `ArtifactStandalone-k6l8a4o3`, passed save and cold relaunch of a controlled valid return-state fixture, preserving reversed endpoints 14?32, two points, D10 not yet rolled, artifact mask 32, one wounded report and pending Physicians. No duplicate land fighter roster. This is real runtime persistence evidence for a controlled postbattle state; a live ocean landing and subsequent return attrition were not executed.
- **AI:** fixed a verified callback ordering issue in Skald_AIController. The active-fighter removal delegate fires during its previous activation, so an AI with consecutive activations could fail to schedule its next turn. Explicitly reschedule after clearing the completed withdrawal. The final Unreal fixture executes the production AI controller's actual timer and activation path, with a critically injured carrier and a same-side ally. It verifies evacuated cost/artifact and subsequent ally activation. Two initial fixture retries failed because ownership was bound too early and the fixture reused a single timer frame; corrected fixture setup and monotonically advanced timers. Final suite passed.
- **Same-process restart:** `ArtifactStandalone-80xtsvi4` reached verified fresh placement after quitting the actual restored withdrawal snapshot, then the process exceeded its exit deadline under concurrent rendering. The sequential retry `ArtifactStandalone-lnwf2ivq` passed the actual fresh placement check and exited zero (PID 11724).

### Visual evidence

Both host/client briefing and withdrawal command captures were examined at both requested resolutions. At ultrawide, the shortened route caption fits one line, the wounded Orc's HP and return hint were readable, and the Withdraw command shares the activation slot without intersecting the ability button. The first ultrawide result file was from the earlier revolt because a shared filename was reused; corrected the capture gate to the third battle. In the final 1600?900 results, the return destinations, remaining armies and casualty counts fit without overlap. The local Victory/Defeat labels were correct. All PNGs remain local.

### Remaining scope and certification

The current milestone validates normal and reversed same-machine network gameplay, actual voluntary withdrawal and defender route choice, a real defeated attacking warband and two completed conquest chains, dead-cost accounting, individual wounds, optional recovery and cold persistence. Live evacuation of a previously assigned artifact carrier was tested in the AI authority fixture; full live carrier interception/pickup/evacuation across multiple players remains broader coverage. The all-four-edge exercise uses actual grid actors with isolated initial placements. Multi-cell edge cases, actual failed and successful disengagement sequences immediately before withdrawal, the 18-point maritime capacity boundary in a live naval battle, live failed great-ocean landing, subsequent attrition and hostile return, and manual keyboard/mouse checks still need targeted integration. The 18+2 capacity and 12/4/5/3 accounting are covered by portable fixtures; the actual Unreal fixture uses a two-point remaining-capacity boundary. Full two-phase sieges, automatic round-ten repulsion, player-selected equipment evacuation, independent concurrent fleets, distant AI withdrawal pathfinding and Legendary Warriors are outside the current implemented scope. Separate-machine and freshly packaged multiplayer certification remain open.

Final UE 5.5.4 Editor and game builds completed successfully. The final 91-case suite included the AI handoff fix. Full portable and Python suites were run, and all published evidence is text-only.
