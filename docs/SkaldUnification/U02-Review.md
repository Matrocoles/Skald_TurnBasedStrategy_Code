# Skald campaign foundations and test handoff

The rules baseline is Volume II v2.4 through amendment 105, atlas revision 02. This review extends the original 17-row audit at 12d43e6. It distinguishes a developer-confirmed opening playtest from the new code that still needs a build. Keep the local UE 5.5.4 fixes when integrating the changes from this branch. The older 67-test result predates this change.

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

## Network test procedure

Build SkaldEditor Win64 Development. Use one new log per run. Start a host and a client with the normal lobby flow. Add `-SkaldOpeningProbe` to both game processes. Select factions and lock in. Do not enable a second driver that also presses the opening controls. The probe runs only on local human controllers in non-shipping builds. It rolls, chooses self for deployment and opponent for campaign, then submits legal deployment requests through normal RPCs. Repeat with `-SkaldReverseChoices` on both to swap choices. Also test a human versus AI. An AI winner chooses itself.

Run the verifier on the server log after the campaign starts. The server trace checks two distinct seats, roll winners, chosen priority, alternating budget deltas, both totals and the active opener. It cannot certify rendered prompts or client state agreement. Verify those on each screen. A tie must prompt a fresh roll. Verify that an unresolved tie never grants a choice.

```sh
python Scripts/verify_tabletop_opening.py Saved/Logs/Skald.log
python -m unittest discover -s Tests
g++ -std=c++17 Tests/CampaignIncome.cpp -o /tmp/income
/tmp/income
g++ -std=c++17 Tests/TotalWarOpening.cpp -o /tmp/opening
/tmp/opening
```

Run the existing rules suite separately. Recheck the prior round-12 archer stall before attempting five completed battles. Preserve the existing legacy network path for regression comparison.
