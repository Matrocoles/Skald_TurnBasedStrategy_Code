# Skald campaign foundations and test handoff

The rules baseline is Volume II v2.4 through amendment 105, atlas revision 02. This review extends the original 17-row audit at 12d43e6. It distinguishes a developer-confirmed opening playtest from the new code that still needs a build. This increment is based on the integrated UE 5.5.4 checkpoint 5756c94. Retain the local content assets for playtesting. The older 67-test result predates this change.

## Opening and campaign comparison

| Rule or audit ID | Finding | What to verify next |
| --- | --- | --- |
| OT-3-1.R01 and R02 | The server shuffles capital and ordinary decks separately. Each seat gets 3 plus 18. No neutrals at setup. Opening playtest reported successful. | Compare identical ownership on both machines. |
| OT-ATLAS-ADJ.R01 | 42 sites, 84 declared links, 83 immediate links. The exported table has a legacy Spring Isle at 16. Retain actor IDs, resolve aliases and exclude only that legacy site. | Check a post-travel snapshot and saved game. Sea transport eligibility still conflicts with ordinary adjacency. |
| OT-3-2.B009 to B012 | Independent roll, winner choice, alternating 1–5, 69 reserve and 30 extra guards. A batch goes to a single owned site. | Exercise both choices, ties, short batches, duplicate input and attempts to spend another seat's points. |
| OT-3-2.B013 to B015 and OT-2-2 | Aggregate garrisons retain the first ten. A captured capital with fewer than ten locks all remaining points. New reinforcement orders must repair deficits first. | Separate roster pools and indivisible Legends remain outstanding. |
| OT-3-3.B001 | A new contest chooses the campaign opener. The two-seat cycle alternates from that choice. | Check round two after battle return. Fate deck initialization is pending. |
| OT-4.B001 to B005 | The current turn entry prepares income directly. No active Round 1 Fate. | Add reveal before ocean attrition, ordered revolts and artifact decisions. Calculate control only after those decisions when enabled. |
| OT-6-1.R01 and R02 | Replaced ceiling and additive legacy income for version 1. Seven replaces the base on each seat's first turn. Later base uses integer floor. Six complete-realm bonuses stack independently. | Take a territory before the second seat acts. Check seven at 20, then six at 20 on that seat's next turn. |
| OT-6-2.B001 to B006 | Controlled capitals only. No capital forfeits the grant. Each order must respect deficits elsewhere. Human and AI use the server deployment path. | Artifact cash-ins of five or three must go to the paying capital before ordinary allocation. Neutral growth is separate and pending. |
| OT-7-1.B008 | Track two distinct targets per seat on turn one. Repeat attacks remain eligible. Store targets in the player snapshot. | Return from battle, repeat one target, reject a third and allow it next turn. |
| OT-7-3.R01 | Conflict. The source helper accepts a ten-point budget. The tabletop requires at least twenty in actual deployed Costs and a real ladder. | Enforce after roster and siege selection, including AI. A budget alone cannot certify this rule. |
| OT-4.R01 | Conflict. Engineering, Treasure and Movement still run as separate phases. | Replace them with up to three mixed actions, repeats subject to eligibility, once per capital for Engineering, Fate extras tracked separately. |
| OT-4.B008 and OT-3-5 | Partial. Existing turn handoff lacks survivor roster unlock, healing and eligible neutral growth. | Track creation turn and original territory before granting neutral growth. |
| OT-13.R01 and R02 | GameMode tests territory ownership. Retaining a non-capital should permit continued play without income. | Verify full conquest, simultaneous elimination and disconnect policy independently in packaged games. |

## Tactical audit follow-up

| Prior rows | Current evidence and remaining work |
| --- | --- |
| TT-4-0.R01 and R02 | GridBattleManager now has BeginInitiativeTieReroll. Retire the old blanket tie-conflict claim. Verify repeated ties, activation order and network dice agreement each round. |
| TT-4-0-1.R01 | FighterPawn uses two actions per activation. Legal repeats and reaction timing still need case tests. |
| TT-5-2.R01 through R03 | The earlier audit recorded thresholds of 3+, 4+ and 5+. Recheck modified STR versus DEF against the HUD and actual damage resolution. |
| TT-5-3.R01 and TT-6-2.R01 | Confirm critical and natural-face overrides, cover, line of sight and terrain using measured tabletop examples. No movement architecture change in this increment. |

These findings cover the original audit rows and opening foundations. The registry's remaining candidate blocks are not all independently adjudicated. Keep legacy saves at version zero. Start a fresh campaign to exercise version one. No automatic conversion of in-progress campaigns is attempted.

## Integrated network tests

Run from the existing Windows project with its local assets and the editor closed. The network driver is compiled for Development Editor automation. Run the following commands separately and inspect each report under Saved/Diagnostics.

```powershell
python Scripts/test_network_match.py --engine-root D:/UE5.5.4 --build --rules-only --timeout 180
python Scripts/test_network_match.py --tabletop --placement-only --timeout 240
python Scripts/test_network_match.py --tabletop --placement-only --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 240
python Scripts/test_network_match.py --tabletop --observe-sync --timeout 600
```

The integrated driver requests normal initiative rolls and waits for the winner's choice widget. Default runs choose self for deployment and opponent for the campaign. Reverse runs swap both choices. Each seat submits up to five points through ServerDeployUnits and waits for its reserve to change. There is no separate input probe. In legacy sessions the original placement path remains available without the tabletop flag.

Require matching replicated territory IDs, two completed contests, valid winner decisions, alternating reserves, 21 holdings, three capitals, 120 total points and 30 guards per seat, and the chosen campaign opener. The host trace validates the server's outcomes. The placement test does not compare every client actor or prove visual correctness. Add --capture-overview for a DX12 screenshot run. Use a human versus AI session to verify AI choices, a tie reroll, garrison repair, and a mid-reinforcement save reload. Recheck the round-12 archer stall separately.

## Portable checks

```sh
python -m unittest discover -s Tests
g++ -std=c++17 Tests/CampaignIncome.cpp -o /tmp/income
/tmp/income
g++ -std=c++17 Tests/TotalWarOpening.cpp -o /tmp/opening
/tmp/opening
```

Python tests use synthetic logs, including one intentionally mismatched pair. Portable C++ tests model gameplay without Unreal actors. Neither substitutes for a Win64 build or live multiplayer test.

## U02 validation update

The current source validation is summarized in [U02-Validation.md](U02-Validation.md). All four documented integrated commands passed, along with the additional emulated tactical smoke and portable checks. The initial U02 build had no compilation errors. No source fixes were required for the executed scenarios. Retain the review's outstanding rule discrepancies and the remaining manual/packaged/full-match validation gates.
