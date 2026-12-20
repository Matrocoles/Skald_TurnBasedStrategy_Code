# U02.1 local campaign-turn validation

Validated 20 December 2026 in the existing local Skald project using UE 5.5.4. Upstream source ca7f242139a9ca478266b6ee3242a56421abe1b2 descends directly from the validated U02 checkpoint 81cb0fe3e3a68ac52325343436aac8e39096841d. Local assets, editor configuration, save files and the pre-existing Git stash were preserved. The changes in this validation increment add targeted automation and remove a redundant on-screen phase debug message. No tabletop rule changes were necessary.

## Actual validation results

| Scenario | Result | Evidence |
|---|---|---|
| Initial SkaldEditor Win64 Development build | Passed first attempt. 19 actions, 89.61 s total. | [Build excerpt](Diagnostics/U021-Baseline-Build-excerpt.txt) |
| Initial regression | 68 passed, zero failures/skips, including the supplied SaveRoundTrip. | [Report](Diagnostics/U021-NetworkMatch-u1r_0fal-Report.json) |
| Final SkaldEditor Win64 Development build | Passed. Seven actions, 16.41 s total, MSVC 14.38.33145, SDK 10.0.22621.0. | [Build excerpt](Diagnostics/U021-Final-Build-excerpt.txt) |
| Final Unreal regression | 70 passed (46 clean, 24 with warnings), 0 failed, 0 skipped/in progress. | [Report](Diagnostics/U021-NetworkMatch-7lsu1w11-Report.json), [individual test results](Diagnostics/U021-NetworkMatch-7lsu1w11-AutomationTests.json) |
| Python trace/launcher unit tests | Six passed. Intentional mismatched territory fixture correctly rejected. | python -B -m unittest discover -s Tests |
| Portable C++ rules | CampaignTurn, CampaignIncome and TotalWarOpening passed. | MSVC C++17; supplied campaign fixture exercises both opener orders for eight modeled rounds |
| Initial normal and reversed opening | Both passed 4 checkpoints, 28 batches; reversed run 35 ms lag, 1% loss, 5 ms jitter. | [Normal](Diagnostics/U021-NetworkMatch-2d9qtf2v-Report.json), [reversed](Diagnostics/U021-NetworkMatch-lny8rd4c-Report.json) |
| Initial emulated battle return | Passed all 15 checkpoints. | [Report](Diagnostics/U021-NetworkMatch-rmadg66d-Report.json) |
| Final normal two-round campaign scenario | Passed all five stage checkpoints plus explicit grant, move rejection, turn order and army reconciliation checks. 54.29 s. | [Report](Diagnostics/U021-NetworkMatch-_55xx0xl-Report.json) |
| Final reversed two-round campaign scenario | Passed all five stage checkpoints and explicit rule checks, with 35 ms lag, 1% loss, 5 ms jitter. DX12 offscreen, 76.72 s. | [Report](Diagnostics/U021-NetworkMatch-i5nmggu4-Report.json) |
| Final emulated tactical smoke | Passed all 15 checkpoints. 87.36 s. | [Report](Diagnostics/U021-NetworkMatch-wh_xjqfo-Report.json) |
| Blueprint compatibility | Ten relevant local Blueprints loaded and compiled in memory, generated classes present, commandlet exit 0, zero errors/warnings. Status property is not exposed by the Python API. No packages saved. | [Commandlet excerpt](Diagnostics/U021-BlueprintCheck.txt) |
| Rendered EndActions HUD | Actual host/client DX12 captures inspected; current round, active seat, remaining action count, Fortify and End Turn visible. Debug overlay removed. No Blueprint runtime errors observed in captured network run. | Local Host-Overview.png and Client-Overview.png in Saved/Diagnostics/NetworkMatch-i5nmggu4 (also preserved on local safety branch) |

## Scope of the multiplayer scenarios

All live runs use a same-machine listen server and separate client. The two-round scenario runs normal server commands with a valid tabletop opening, chooses not to attack during those strategic turns, and never sets gameplay state directly. Each seat receives the correct reserve allocation and verifies two independent initiative contests with the requested choices.

- Both peers see the chosen opener take round 1 first, other seat round 1, opener round 2, other seat round 2, then opener round 3. The final scenario stops at the beginning of round 3.
- Both seats receive exactly seven points per round in the sampled ownership layouts. Final armies are 134 each (120 starting points plus two seven-point grants). No full-realm bonus was present in these live layouts. The portable income fixture covers complete realm combinations.
- Each seat requests duplicate End Attack, then spends three legal actions in its first turn by moving two groups to a friendly territory and subsequently moving one original mobile point from it. The invalid zero-point request, locked-arrival transfer, disconnected owned territory request, out-of-turn movement and fourth action are all rejected by normal server validation. Both seats finish round two with zero actions spent. The final host/client public-state strings agree, and grants reconcile to total armies. Extracted trace markers and report values preserve the evidence.
- The battle smoke exercises fighter selection, two completed legal attack presentations and matching authoritative dice values, result acknowledgement, return and transition to EndActions. The smoke fixture deliberately calls EndBattle after two attacks; natural battle completion and victory are separate gates.
- The network runner terminates test processes after collecting evidence. These exit statuses are not packaged graceful-shutdown results.

## AI and persistence coverage

The supplied named test Skald.Campaign.EndActions.SaveRoundTrip ran and passed in the initial and final suites. It checks serialization and reset of the action record.

Two focused tests were added and passed in the final report:

- Skald.Campaign.EndActions.RestoreAndContinue writes a unique disposable slot, reads it via the save library, restores through the native GameMode load path with two participants, verifies turn/round/phase, stable identity, restored troop counts, adjacency and attack/action history. It rejects a disconnected route and zero amount, rejects locked arrivals, spends the remaining third action, and rejects a fourth without changing the army count. The slot is deleted by the fixture.
- Skald.Campaign.EndActions.AICompletion resumes a production AI in EndActions and runs its decision/timer flow on an authority world. It checks the AI hands the turn to the human, the human receives exactly seven on their first turn, AI actions stay within the budget, and an inactive AI cannot end the human turn.

These tests execute actual Unreal authority/load code. The AI test is an isolated authority fixture, not a live human/AI network playtest. Full multiplayer save/resume remains unsupported.

## Corrections and modified files

- Source/Skald/Skald_TurnManager.cpp, BroadcastCurrentPhase: remove the unconditional green on-screen phase-debug message which overlapped the host's rendered HUD. Existing phase logs remain.
- Source/Skald/Tests/NetworkMatchDriver.cpp: add opt-in two-round campaign driver using real RPCs, replicated state checks, negative commands, grant traces, final-state observations and actual EndActions HUD capture.
- Scripts/test_network_match.py: add --campaign-turns, launch the new driver, require opener order, both seats' action counts, rejection feedback, grant reconciliation and final state agreement.
- Source/Skald/Tests/CampaignTurnSaveTest.cpp: add save restoration/continuation and AI completion fixtures.
- Scripts/verify_campaign_blueprints.py: reproducible in-memory compile of the local relevant gameplay and UI Blueprints.

The upstream build was successful. During development, the new driver initially required correction of two TActorIterator dereferences (C2664). The first restore fixture retained a replaced temporary PlayerState and represented only one survivor, triggering legitimate match termination. The fixture was corrected to use the actual restored player and two seats. Neither was a production rule defect. The final build and all 70 tests passed.

## Reproduction

From the existing Windows project:

    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --build --rules-only --timeout 180
    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --campaign-turns --timeout 240
    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --campaign-turns --reverse-choices --capture-overview --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 300
    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --observe-sync --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 600
    python -B -m unittest discover -s Tests

Blueprint commandlet: UnrealEditor-Cmd.exe Skald.uproject -run=PythonScript -script=<project>/Scripts/verify_campaign_blueprints.py -EnablePlugins=PythonScriptPlugin -unattended -nop4 -nosplash -nullrhi -nosound. No save calls are made.

## Remaining discrepancies

- Fortification is the only implemented end action. Canonical Engineering and Artifact Search, repeat restrictions, cap-specific engineering, and Fate extra actions remain pending. Legacy phase compatibility remains source-supported.
- Fate reveal/crossing/revolt/cash-in opening steps are scheduled but lack interactive effects. Neutral growth, ocean attrition and transport, healing, capital siege prerequisites and persistent roster accounting are pending. Full U00 rule review and tactical measurement decisions remain unresolved.
- Human/AI complete actual match, live rendered mouse/keyboard interaction, two physical machines, packaged run and graceful packaged shutdown are outstanding. The rendered HUD was inspected visually and the native commands were automated. Disk save/restore was tested in a standalone authority fixture, not multiplayer restoration.
- All five natural battles, complete conquest through terminal victory, and restored-match victory remain independent certification gates. The headless one-battle smoke uses a controlled conclusion.
- The local assets are required to reproduce these results. The remote source branch does not contain the developer's 5,716 local content changes. No assets or personal config were committed.

Read [U02-1 rules and scope](U02-1.md), [HANDOFF.md](HANDOFF.md), and the [unification roadmap](SKALD_UNIFICATION_ROADMAP.md).

Publication note: GitHub rejected the initial push because the repository exceeded its LFS budget. The two PNG captures remain locally in the diagnostics directory and in the local codex/skald-u021-local-hud-evidence branch. The published validation commit excludes those PNGs; text reports and source changes are retained.
