# U02.2.1 Windows integration and validation

Integrated 7113b368db25a84eb8d700c477318f037b321668, directly descended from 1abb1f56ed19555c8602a2436b9d5d740cadf84e. Local UE 5.5.4 Development Editor and developer assets are used. Volume II OT-3-2, OT-5-3, OT-7-6 and OT-13 govern the relevant changes.

## Findings and corrections

- `NetworkMatchDriver::SeedRevoltScenario` now waits for the opening seat to deploy its initial income. The first live attempt (NetworkMatch-qdw6ijwj) established a 17-point capital and nine rebels instead of the intended ten and five because the fixture ran before the grant. It was stopped with the evidence retained. Ordinary production deployment rules are unchanged.
- `UGridBattleManager::UnregisterFighter` no longer treats a non-active casualty as completion of an activation. In NetworkMatch-9x7hkz9w, round nine, a defender killed an attacker with a second action still available. Removing the dead attacker incorrectly switched selection ownership to the opposing side while the defender was still active; every new activation was rejected and both watchdogs fired after 55 seconds without progress. The fix preserves the active fighter, refreshes remaining activation counts, keeps the selecting side when no fighter is active, and ignores duplicate removal. Terminal battle evaluation is still performed when a side has no living fighters. `Skald.Battle.Activation.CasualtyPreservesActiveSide` reproduces the lethal casualty handoff and checks actual activation completion and duplicate callbacks.
- The natural runner now uses its existing incremental log marker reader and diagnoses tactical stalling on either peer rather than waiting for the overall budget. All strict battle, roll, reconciliation and conquest checks are retained.
- `Scripts/verify_campaign_blueprints.py` now includes the battle mode, preparation, fighter selection and result assets in addition to campaign HUDs. The commandlet checked 15 Blueprints, zero errors and warnings, without saving packages.
- The existing authority-world AI commander fixture checks 14 stationed points, seven rebels, four regulars withdrawing, ten garrison points remaining, a renewed prepare stage and rejection of a repeated withdrawal. A new live controlled smoke check exercises this same legal evacuation and verifies the server's original rebel budget. Natural mode retains the five-versus-ten fixture.
- OT-13 explicitly requires zero remaining owned territories for elimination. Losing a last capital while retaining regular land does not eliminate the player. The new authority fixture exercises the production neutral ownership mutation and checks the final-territory terminal result.

## Validation to date

| Run | Actual result |
|---|---|
| NetworkMatch-ohe7_qpf | Incoming build successful, 19 actions, 98.42 s. 74 Unreal tests passed. |
| NetworkMatch-jjqr52ro | Fixture-timing correction built in 17.36 s, 74 tests passed. |
| NetworkMatch-_ii2lm48 | Casualty activation correction built in 21.82 s, 75 tests passed (49 clean, 26 warnings, zero failed/skipped). |
| Portable C++ | All four suites passed, including 1,920 roll cases and the whole-fighter garrison selection tests. |
| Python | All 9 tests passed, including rejection tests for divergence and invalid natural outcomes. |
| Blueprints | 15 compiled in memory, 0 errors, 0 warnings. |
| NetworkMatch-njcl25fd | Natural scenario passed six checkpoints, 645.53 s, normal choices. |

The successful natural scenario completed a five-point revolutionary assault on a ten-point capital (22 synchronized rolls) and a ten-point assault on the three-point neutral created by withdrawal (15 synchronized rolls). Capital defense retained 10 points, no rebels survived. Neutral conquest retained ten attacker points, one occupation point remained at the origin, and the captured territory acquired next-turn unrest due on turn three. Both peers restored original factions and agreed on all 42 territories, the six-point post-revolt grant and final campaign state. The runner did not force either battle to end. The campaign checks and prior-conquest fixture are controlled; tactical actions and dice are normal authoritative gameplay. The headless same-machine runner stops its own processes at completion. This provides no packaged or separate-machine shutdown certification.

## Remaining validation

Live pending-revolt save/relaunch and natural AI-commanded revolutionary combat still require a dedicated save-travel and production-AI harness. The authority-world save fixture continues a saved pending decision and the AI fixture exercises actual preparation and withdrawal, but neither constitutes a live completed AI or restored match. Individual persistent roster identities, tactical withdrawal, all five canonical battlefield geometries, ladders for empty neutral capitals, named garrison reservations, transport, and full match from normal opening through victory remain dependent on their established milestones.

## Further executed results

- NetworkMatch-8yzgrv3n: final six-action build succeeded in 21.35 s. All 76 Unreal fixtures passed (50 clean, 26 with warnings, zero failed/skipped), including the last-capital versus last-territory elimination test. The new Python phase test brings the Python suite to 10 passing tests.
- NetworkMatch-lkut3cet: reverse choices, 35 ms latency, 1% packet loss and 5 ms jitter; both natural battles and all six runtime checkpoints completed in 733.67 s. Original launcher classified a transient first return phase disagreement as infrastructure failure: host Phase=1, client Phase=7. Both reached the same committed reinforcement snapshot. The corrected verifier requires the legal first return phase (Revolt or Reinforcement), exact committed revolt and neutral public states and Attack phase after the second battle. Archived logs independently passed that stricter settled-state verification, with 31 and 15 identical roll IDs/faces, two guard points lost, eight defenders surviving, ten conqueror points and one source occupation point. The original failed report and separate revalidation are retained.
- NetworkMatch-a_9ppn2s: normal controlled smoke passed all five checkpoints in 78.98 s, with actual server confirmation of four regular points evacuated, ten garrison remaining and seven original rebels. Both peers agreed after the controlled battle and grant. It is a smoke fixture, not natural combat evidence.

The first reversed partial-withdrawal smoke (NetworkMatch-rnfwavtk) timed out before the fixture was seeded. The missing seed was consistent with an over-restrictive mixed-neighbor criterion. The fixture now accepts any friendly legal capital withdrawal route, including an adjacent friendly capital, and checks the actual revolt modifier before selecting a capital. The source remains unchanged for normal gameplay.

- NetworkMatch-z5v4ajj3: final four-action incremental build succeeded in 14.85 seconds. 76 Unreal tests passed, with no failures or skips.
- NetworkMatch-7yj37mnh: reversed partial-withdrawal smoke under 35 ms latency, 1% packet loss and 5 ms jitter, passed all five checkpoints in 107.48 seconds. The remote defender performed a legal four-point evacuation, leaving ten garrison points and seven rebels committed. Both seats reconciled and restored factions.

- NetworkMatch-d7z1douu: final end-to-end reversed natural scenario on the final compiled source, passed all six checkpoints in 629.79 seconds (35 ms latency, 1% loss, 5 ms jitter). Both peers agreed on 23 capital-battle rolls and 15 neutral-battle rolls. Two garrison points died, eight survived, all five revolutionaries died. The neutral assault dispatched ten from eleven points, retained all ten survivors, left one point at origin and scheduled the conquered territory for turn-three unrest. The final original launcher report is Passed.

### Scope of live save and AI validation

The save and load widgets explicitly require NM_Standalone, so the current listen-server two-human driver cannot exercise the supported save UI or load path. The existing disposable authority-world RestoreAndContinue fixture and SaveMidChoice test passed. Live standalone relaunch and a completed battle with a production AI revolutionary commander are still unexecuted. A new standalone/AI driver is required for those additional scenarios. The last-capital versus last-territory rule passed in the new authority fixture; a live terminal revolt match remains outstanding. No developer save slot was modified.

### Reproduction

- python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --build --rules-only --timeout 240
- python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --revolts --timeout 150
- python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --natural-revolts
- Append --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 for the emulated runs.
- python -B -m unittest discover -s Tests -p 'test_*.py'

All local binary assets, user configuration, screenshots and stash are preserved. The verified source uses existing locally installed content, not a fresh remote checkout.
