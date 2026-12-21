# U02.4.1 | Tactical artifacts integration and validation

Incoming `ce1ccfe2edcbb88c95a756d04d57a651cec6b56a` directly descends from locally validated U02.4 `db8aefc063ed63ef4609eef969cff0807eaab1cf`. The local UE 5.5.4 project content, configuration, saves, screenshots and stash were retained. Read the [scope](U02-4-1-TacticalArtifacts.md) and governing Volume I §§8 and 14 and Volume II §10 (consolidated amendments through #105).

## Implementation and corrections

- The incoming branch compiles and adds replicated carrier/active/reserved masks, planning, drop cells, per-item usage and campaign custody. The compact tactical HUD provides carrier selection, conflict replacement, optional effect control, leave-at-origin and pickup. Exact model measurements, reaction and secondary classification, named carrier continuity, Fate suppression and detailed siege recovery remain dependent on later milestones.
- `FighterPawn.cpp` now declares the effective attack snapshot once before selecting physical or numeric resolution. The numeric fallback and manual dice checks use the same attack dice, Power and Armour modifiers. Disengage rejects queued attacks and excludes destroyed enemies from its per-enemy check count.
- `Skald_TurnManager.cpp` releases the one-shot restoration timer handle at callback entry. A still-unavailable overview can schedule the next bounded retry. In a rendered natural revolt run the first result reached battle return but the second retry was prevented by the executing timer handle, leaving the campaign frozen. The existing 15-second watchdog and authority checks remain in place.
- `NetworkMatchDriver.cpp` waits for replicated seeded artifact custody before choosing a transported artifact, observes persistent active-seat round state even if a short reinforcement phase has already passed, and captures actual tactical planning/inspection widgets through the existing test harness. It can save a postbattle checkpoint for standalone verification. The postbattle fixture preserves resolved public state and converts the non-active participant to AI solely for test restoration. It does not simulate an additional battle.
- `TacticalArtifactsTest.cpp` checks fresh artifact-free engagement state and adds real movement/action-cost checks for multi-enemy Disengage, Boots and Elven Agility. `Tests/TacticalArtifacts.cpp` adds portable multi-enemy, ordinary and Elven thresholds, and one-reroll limits.
- `Scripts/test_network_match.py` adds `--capture-tactical` for actual rendered battle HUD validation. The first DX12 rendered run terminated in `FAmbientCubemapCompositePS` because its required sampler was unset. Tactical capture uses a test-only `ShowFlag.AmbientCubemap 0` override. Ordinary gameplay settings, engine source and assets are unchanged.
- `Scripts/test_artifact_standalone.py --postbattle` launches an independent standalone save and relaunch, using only disposable generated slots.

## Executed baseline

| Check | Result |
|---|---|
| Incoming UHT and SkaldEditor Win64 Development | Passed, `NetworkMatch-k8cv824u` |
| Incoming Unreal suite | 83 passed, zero failures/skipped |
| Portable C++ | Seven suites passed, including 225,280 legal artifact loadout transitions |
| Python | 17 passed |
| Corrected attack snapshot and fresh battle cleanup | Build and 83 tests passed, `NetworkMatch-6opa_ld_` |
| Normal tactical Engineering | Passed, `NetworkMatch-iov8o_5g` |
| First reversed tactical Engineering | Timed out, `NetworkMatch-jjnspx5s`. Client saw end actions before the artifact seed replicated. Driver correction applied. |
| Second reversed tactical Engineering | Reached the final campaign checkpoint, `NetworkMatch-rta_ulna`, but the client missed the first short reinforcement observation. Driver changes preserve the same exact turn sequence requirement. |
| First rendered tactical natural revolt | Failed in UE RenderCore shader parameter validation, `NetworkMatch-8k0qdc4w`. |
| Second rendered tactical natural revolt | Completed an authentic capital battle. Stalled on campaign restoration after the first retry in `NetworkMatch-aqhbbv8b`. The two test processes were stopped for the retry correction. |
| Rebuilt restoration and Disengage fixes | 83 passed, zero failures/skipped, `NetworkMatch-97qw2edj`. Both artifact tests succeeded without warnings. The suite contained 28 tests with pre-existing warnings. |
| Reversed tactical Engineering retry | Passed, `NetworkMatch-qp0zc1x6`, 35 ms lag, 1% packet loss and 5 ms jitter. |
| Existing normal artifact searches | Passed, `NetworkMatch-hzkd2rb4`. |
| Existing reversed artifact searches with emulation | Passed, `NetworkMatch-zd_v5re7`. |
| Existing Engineering | Passed, `NetworkMatch-botmh_vs`. |
| Existing campaign rounds | Passed, `NetworkMatch-5ugwmack`. |
| Normal rendered natural tactical artifacts, 1600×900 | Passed, `NetworkMatch-155798up`, 906.31 seconds, 44 matching physical rolls across two legitimate battles, defender carrier slot 6 with mask 32, target territory 2 captured with mask 32 by player 256. Both peers returned successfully. |
| Postbattle standalone save and relaunch | Passed, `ArtifactStandalone-doz58oi0`. Both independent processes exited normally after verifying the captured artifact, board ownership, armies, revolt state and absence of stale tactical artifact state. |
| Full 83-test suite after expanded artifact-effect and UI tests | Passed, `NetworkMatch-4z2xvi57`, 56 clean and 27 with warnings, zero failures/skipped. Both tactical artifact fixtures passed without warnings. |
| Final editor build and expanded suite | Passed, `NetworkMatch-02nnxy0u`, 83 tests, zero failures/skipped. |
| Final Blueprint commandlet | Passed, 17 assets compiled in memory; zero commandlet errors/warnings, `U0241-Blueprints.log`. No packages saved. |
| Existing headless natural revolt and neutral conquest | Passed, `NetworkMatch-cgona4gk`, 46 matching rolls and two natural battles. Final conquered holding owner, army count, unrest and active phase reconciled. |
| First reversed ultrawide natural tactical artifacts | Reached natural neutral combat with matching carrier slot and actual planning confirmation, `NetworkMatch-d2b3f9gt`. The watchdog stopped the run immediately after an authoritative round-four initiative roll completed because it did not treat initiative results as progress. |
| Final reversed ultrawide natural tactical artifacts | Passed, `NetworkMatch-24ri_fyz`, 786.86 seconds, 47 matching physical rolls, two legitimate tactical battles, matched carrier slot and artifact mask, three captures, 35 ms lag, 1% packet loss and 5 ms jitter. |

The successful normal rendered scenario confirms the restoration retry correction in a real streamed world. The first battle had no artifacts, and the subsequent neutral battle had an active Pendant. The actual planning widget was used to lock in, both peers inspected the same item, and ordinary combat eliminated the defending roster. The attacking player retained the Pendant on the conquered holding. The postbattle snapshot was converted to a single-player test fixture, saved by a standalone process and restored by a second process. This verifies the native standalone save/restore path on an actual post-conquest board, with the intervening multiplayer battle represented by a validated snapshot.

Visual inspection at 1600×900 found the compact artifact panel legible enough to operate but clipped long ornate button captions, showed a stale previous-round label during new battle planning and captured a camera before its transition settled. The final source resets authoritative battle-round data at planning entry, displays preparation/waiting labels, uses readable body/button fonts with the existing medieval frame, reduces the glyph footprint and waits for a stable planning panel before its screenshot. Further validation is documented below.

At 2560×1080 the corrected fonts and preparation label were confirmed visibly. The planning camera was still pointed away from the battlefield until initiative. The native HUD now focuses the suggested friendly carrier when it first appears or when a new carrier is selected, reusing the existing roster camera and selection handler. Waiting players focus their first friendly fighter once. The test watchdog now records actual initiative completion and round entry independently of movement and combat, retains a bounded 55-second inactivity check and detects four consecutive rounds without new positions, damage or accepted attacks. This preserves stall detection while avoiding the observed false failure on an in-flight legitimate dice roll.

The final 2560?1080 captures confirm the corrected preparation label, readable controls, suggested carrier camera focus, battlefield visibility and enemy artifact inspection. The host and client completed the actual planning confirmation and subsequent battle return. Two concurrent offscreen peers produced a video memory exhaustion warning on the local 8 GB GPU; frame-rate certification remains open. The standard-resolution capture predates the final camera and typography adjustments. A fresh artifact-free engagement after artifact use was covered in the automated fixture; the live two-battle scenarios exercised the opposite order (artifact-free, then artifact). A third immediate artifact-free live battle remains unexecuted.

## Validation scope and residual parity gaps

The portable and Unreal fixtures establish specific rule invariants using controlled initial states. They do not establish all ten artifact effects under every live ability interaction. The existing tactical implementation translates weapon Power and Armour into the current Strength/Defence comparison and uses footprint cells for inches and contact. The implementation uses automatic eligible limited effects with Hold to decline; selecting a particular die and individual optional defence order remain open. Shared Fate reroll history and true model geometry are not implemented. AI carrier assignment and adjacent pickup are supported; dedicated live AI artifact progression, distant-drop planning, tactical siege phases and simultaneous loss recovery still require validation. Complete match and packaged separate-machine certification remain independent gates. No binary assets or screenshots are included in publication.

## Reproduction

Use the UE 5.5.4 local source engine with `python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --build --rules-only --timeout 300`. The two tactical cases use `--tabletop --engineering --tactical-artifacts` or `--tabletop --natural-revolts --tactical-artifacts`. Append `--reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5` for reversed initiative. Normal and reversed natural tactical runs can add `--capture-tactical 1600x900` or `--capture-tactical 2560x1080`, respectively. The latter uses DX12 offscreen with explicit resolution and a test-only ambient-cubemap show flag. Natural runs use the existing 2,400-second total budget and per-battle watchdog. After a successful natural artifact capture, use `python -B Scripts/test_artifact_standalone.py --engine-root D:/UE5.5.4 --fixture NetworkMatch-<run-id> --resolution 1600x900 --postbattle` to exercise independent save and restore processes. Disposable test save slots and screenshots stay local.
