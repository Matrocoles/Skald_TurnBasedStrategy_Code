# U02.7 ? Warbands, Wounds and Recovery validation

## Integration and rule authority

The integration branch is `codex/skald-u027-warbands-integrated`. Incoming commit `da245923f92f02d0d9c807a133b24c320fef0782` was verified against exact parent `474098b0b28fb7044ed046a9bd3a819bc82c14c6` and integrated by fast forward. The pre-integration working tree contained 474 local changes and one existing stash. The illustrated Fate atlas remains local with SHA-256 `f9e85b1bfe8a682538e72fccb4df3640159428d0569f83fb97495f86bf4ae51c`.

Volume II ??7.4 and 11.1?11.4 and Fate 16 govern the survivor ledger, whole-fighter orders and D10 recovery. Recovery is available only for living fighters wounded during the battle, is floored to whole HP and capped at maximum. Field Physicians permits one optional replacement per completed battle, including a worse result. The established campaign point ledger remains responsible for casualties. A capital requires ten points left behind and a regular holding requires one. Whole survivors left behind become stationed until the end of the turn. Ordinary locks and recovery reports expire at turn end.

## Changes

- `OverviewHUD.cpp` fixes the duplicate local banner declaration that prevented editor compilation, relocates the Warbands button above the existing event feed, and delays the cached report until the returned territory actor is available. The modal retains the dark and gold presentation.
- `SkaldMainHUDWidget.h/.cpp` include the Warbands modal in existing troop-dialog input gating. The modal itself excludes its own visibility from that query. This also prevents the illustrated Fate chronicle from overlapping the recovery modal.
- `NetworkMatchDriver.cpp` adds the opt-in chained conquest fixture. It seeds a controlled adjacent enemy garrison before play. Attacks, hold orders, artifact lock-in and recovery use the ordinary controller commands. It recognizes an automatically locked attacking roster even if the selection phase passes before the client observes it. This fixes the test driver waiting for a selection submission that a marching warband must never make.
- `Scripts/test_network_match.py` verifies both peers' captured location, commitment, held fighter, complete carried roster payload, survivors, matching authoritative dice and public state. The original two-battle scenario remains available. `Tests/test_warband.py` adds positive and negative evidence tests.
- `Scripts/test_artifact_standalone.py` and the driver support isolated pending-decision snapshots and compare both complete survivor and report arrays after restoration, including identities, profile, HP, costs, location, artifact mask, hold/stationed state and D10 history. The fresh-match check includes the warband ledger and recovery identifier.

## Executed validation

| Check | Result |
|---|---|
| Initial editor UHT and compile | UHT 20 generated files, first compile failed on duplicate Banner, corrected |
| Editor compile and full suite after final changes | Passed, 90 cases, 62 clean and 28 with warnings, 0 failed, 0 skipped. `NetworkMatch-71wgkyv1` |
| Skald game Win64 Development | Passed, final UBT log U027-GameBuild-final-publish.log, three actions including final game link, exit zero. |
| Relevant Blueprint compilation | 19 checked in memory, commandlet exit 0, zero reported commandlet errors/warnings, no packages saved. Reflection does not expose Blueprint status in Python |
| Portable C++ | 11 suites passed, including 184,000 subset comparisons against exhaustive selection |
| Python | 22 passed, including the two added chain trace cases |
| Normal natural revolt + neutral conquest, 1600?900 | Passed `NetworkMatch-zxqrnaxl`, 43 matching dice outcomes, 5 survivors/10 points, two eligible D10, one replacement. Captured Pendant and agreeing postbattle states |
| Wounded standalone restore/resave/relaunch | Passed `ArtifactStandalone-jr_2kv0_`, both processes exit 0, five fighters and five report rows agreed field by field, no pending decision |
| Same-process Fate restart | Passed `ArtifactStandalone-rj9dfvg7` on initial build, final warband-specific reset assertion awaits another run |
| Reverse opening, ultrawide, 35 ms/1%/5 ms | `NetworkMatch-sata07a9` completed revolt, neutral capture and exact held-fighter order. A?B?C reached the third battle with the correct carried roster on the host. Stopped after identifying missing automated prelocked attacker participation before initiative. Test infrastructure failure, chain not certified on that attempt |

The reverse trace captured 17 points in Thond, held a distinct two-point fighter there, and committed 15 points to site 3. Both peers logged eight identical selected identities, including repeated Orc 2h Axe profiles and a wounded 15/17 HP survivor. Server lock-state logs confirmed eight auto-locked attackers and one defending fighter. This establishes the authoritative roster payload and ordinary preparation path. Completion and final reconciliation require the corrected driver.

## Visual findings

Rendered same-machine DX12 offscreen captures at 1600?900 and 2560?1080 show matching tactical results, readable fighter details and the established Fate captions. The ultrawide remote player's Field Physicians and marching-order panels show portraits, HP, the D10 decision, guidance and the hold control. The pending recovery view initially used the fallback Battlefield name even as the atlas was visible, whereas the subsequent marching view correctly named Thond. The report now waits for the matching territory before building its cached view. The modal input gate hides potentially conflicting campaign controls and Fate content while open. The final rendered tests are recorded below. A two-process client video-memory warning and a host world die momentarily obscuring the initiative announcement were visible at both resolutions. These remain presentation/performance observations; no engine or rendering configuration was changed.

## Current limitations

The rule boundary remains unchanged for voluntary tactical withdrawal, failed siege survivors, physical multi-phase capital siege, failed maritime landing return, fleet identity continuity across campaign turns, named Legendary Warriors and prior unimplemented Fates. Ordinary identities intentionally expire at end of turn. The first empty neutral capture without deployed fighters remains point-based. Whole-cost rules and lower replacement rejection are covered by fixtures. Complete live casualty, capital occupation, AI, wrong-seat and stale commands, pending-decision relaunch, multiple rendered roles, separate-machine and packaged certification should be recorded only where directly observed.

## Local evidence

Raw logs and PNGs are retained under `Saved/Diagnostics/<run>`. Sanitized reports and targeted checkpoints are under [Diagnostics](Diagnostics/). No binary assets or screenshots are included in publication.

## Final follow-up runs

- Normal choices, Fate 16, 1600?900 and 35 ms/1%/5 ms: **passed** (`NetworkMatch-d65og01o`). Three natural tactical battles completed. Conquest from site 33 to Argoth (7) ended with nine surviving fighters worth 17 points. The player held a two-point fighter in Argoth, selected the other eight, and conquered site 3 with all 15 points. Both peers agreed on held identity, complete roster and final state. The third battle had 14 matching dice outcomes, and the run recorded 56 matching dice outcomes in total. The captured Pendant moved to site 3 with an Archer (mask 32). Fate remained round 2, card 16, draw count one throughout. The first recovery accepted a replacement and replayed the same request, while the third battle's pending decision was declined. No casualty among the attacking nine occurred in this particular chain.
- Pending recovery standalone: **passed** (`ArtifactStandalone-fe_t0zrz`). A disposable slot was captured before the first replacement. Both save and relaunch processes exited zero and compared nine living fighters and nine report rows with the pending flag still set. The other seat stayed empty.
- Same-process cleanup on the corrected editor: **passed** (`ArtifactStandalone-f0oqt85n`). Reloaded the postbattle match with Fate 16, quit to menu and initialized a fresh match. The check explicitly rejects retained warband rows, report rows, recovery ID or Physicians state.
- The final 1600?900 host recovery capture correctly shows the holding Argoth and the unassigned Pendant. The modal input gate hides the Voyages and Fate controls while open, and the marching view retains the portrait, HP and hold controls. Two button captions wrapped awkwardly at this resolution, so the labels were shortened. The final ultrawide marching-order capture confirmed the shorter next-fighter caption fits on a single line.
- The ultrawide client Warbands dialog is clear and fully within the viewport. Each active role was inspected at one target resolution, with both host/client tactical views captured at both resolutions. Other cross-role Warbands layouts and direct human mouse/keyboard validation remain unverified.

- Reversed choices, Fate 30, ultrawide DX12 offscreen and 35 ms/1%/5 ms: **passed** (`NetworkMatch-isu_0una`). Three natural battles, 60 matching dice outcomes overall, 13 in the chained conquest. The second captured 17 points, then left two at Skarlstorm (site 3) and committed the same eight fighters/15 points to site 1. Final nine living identities and all public checkpoints matched. Two D10 recovery rolls, zero replacements as expected with Fate 30. The shortened navigation label was inspected at ultrawide and remained on a single line.
- Reversed Fate 30 headless attempt `NetworkMatch-931w4bxh`: **execution budget exceeded** before first combat, despite both lock-ins, eight actors spawned and round start. Host reported a 74-second receive delay; no first-round dice agreement was observed. The DX12 rerun passed. The root cause of the headless wait remains unverified.
- Engineering/tactical artifacts and two-round campaign regression `NetworkMatch-5ag0unjf`: **passed**, including synchronized fortification, construction and transport state.
- Final Blueprint recheck `U027Blueprints-final.log`: **passed**, 19 Blueprints in memory, commandlet exit zero, no package edits, reported zero errors/warnings.
- Added a lower-roll and decline check to the existing Unreal Warband fixture, which passed in the full 90-test suite. The first restored end-turn run timed out in the lobby because the newly introduced test mode was missing from the development launcher allowlist; corrected the mode registration and rebuilt.

- Restored end-turn cleanup `ArtifactStandalone-z8w9yyoe`: **passed**, PID 13536 exit 0. The save restored nine living fighters and nine report entries. Normal End Phase and End Turn transferred control to the other seat, cleared all warband and report entries and pending recovery, and preserved the army and relic counts of every outgoing-player territory. The prior lobby timeout is retained as a corrected test-launcher failure.
- Final editor build and UHT-backed UE 5.5.4 regression `NetworkMatch-71wgkyv1`: **90 passed, 0 failed, 0 skipped**, including decline, lower replacement and turn cleanup. Final game compile/link `U027-GameBuild-final-publish.log`: exit 0. Python 22 passed after final runner options; portable 11 passed.

### Remaining certification gaps

Both completed chains had no attacking casualties, so permanent casualty deduction and non-resurrection in a subsequent natural march remain covered by the rule/portable and trace fixtures rather than an observed attacking casualty in a live chain. The first reversed attempt observed a wounded locked payload, while both completed chains independently verify whole-roster identity and HP values; an actual damaged pawn at the start of the second battle was not separately instrumented. The captured relic transferred to the next territory and carrier, but an already-assigned living carrier retaining the same item through another battle remains unverified. The live chain held a regular garrison. Capital whole-cost constraints, lower replacement and duplicate rejection have isolated coverage. Wrong-seat and stale report requests, production AI recovery/warband decision quality, full AI turn completion beyond the observed handoff, and direct user keyboard/mouse interaction need targeted playtests. The current system does not yet support the listed siege/withdrawal outcome paths. The headless first-round timeout remains open. Separate-machine and packaged runtime certification were not performed during U02.7.

No production rules were changed locally. The integration fixes address compile and HUD presentation, and the test driver uses normal commands after a controlled opening fixture.
