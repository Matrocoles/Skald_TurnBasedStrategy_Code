# U02.3 Windows integration and validation

Integrated source 8bc82b249a0ba794cd7515139d94d3e2161552d5, directly descended from a7868d8cde0fd8c27ab0eca45339e4eb3cec58df. UE 5.5.4 Win64 Development Editor and existing developer content. Canonical references are Volume II OT-4, OT-7 and OT-9, especially §9.1–9.4.

## Implemented and verified

The source increment adds War Council construction, inventory, mixed three-action orders, cargo manifests, escort and arrival restrictions, capital assault prerequisites, equipment snapshot persistence and AI engineering. All seven construction categories are represented by eight construction commands because trebuchets may be built as mobile or permanent defensive equipment. The recovered ladder sets are inventory only. Legacy engineering behavior remains supported for noncanonical saves.

The local validation adds authoritative construction tests for all eight commands, invalid IDs/orders, foreign ownership, inactive seats, the three-action ceiling, per-capital limits and no troop/resource charge. Both trebuchet conversions are exercised. An authority-world capital assault fixture checks no-ladder and 19-point rejections, a legitimate 20-point empty neutral occupation, transfer of the smallest ladder set and an external battle-return reconciliation with duplicate result rejection. The battle resolution in that fixture is supplied, so it does not certify a natural siege. The AI completion fixture now verifies actual engineering action history and conservation of the resulting ladder token across its holdings. Save schema 3 round-trips equipment and action cargo, rejects malformed inventory and escort violations, and preserves the action/arrival locks. Existing save schema 2 compatibility is tested.

## Rendered UI and integration corrections

- The first rendered attempt NetworkMatch-wkti9oag could not seed an eligible adjacent engineering route. The validation driver now uses the production friendly path query instead of requiring a direct neighbor. It still requires owned, mobile-capable source and regular destination, shared action count, locked cargo and exact troop reconciliation.
- The second rendered run NetworkMatch-zs2w52so performed both UI transactions and captured images, but Unreal clamped the requested 1600×900 viewport to 888×500. The new capture mode enforces exact PNG dimensions, and passes -ForceRes to Unreal without changing personal settings.
- NetworkMatch-ef77kgkf passed at exact 1600×900. Both players opened War Council, navigated next/previous, selected and confirmed ladders, opened baggage, canceled, reopened and selected a ladder to transport. The driver uses actual native button delegates and the public HUD submission API; it does not synthesize physical mouse input. All ten screenshots remain local.
- The widescreen captures exposed overlapping red debug error notices and an oversized engineering announcement. End-of-Turn Actions now use the existing status area for feedback; rejected actions also appear in the activity panel. The War Council modal participates in the existing map-click guard. Cargo dialogs reject out-of-turn opening. Stock labels have a consistent second line and singular/plural baggage labels are accurate. Rendered UI revalidation follows.

## Actual baseline results

| Run | Result |
|---|---|
| NetworkMatch-2zc8wamg | Incoming 19-action editor build passed in 86.34 s; 77 Unreal tests passed, including the previous 76. |
| NetworkMatch-70rr7_ot | Rendered driver built in 17.27 s; 77 tests passed. |
| NetworkMatch-qq0a0p2t | Authority and assault fixtures built in 17.54 s; 79 tests passed (52 clean, 27 with warnings, zero failures/skips). |
| Portable C++ | Five suites passed; Engineering covered all 256 command values, 7,350 transfer cases, caps, conversion and assault conditions. |
| Python | 13 tests passed. |
| Blueprints | 15 compiled in memory; zero errors/warnings, no packages saved. |
| NetworkMatch-3xnsn1_1 | Normal headless Engineering passed both rounds and all five checkpoints in 57.72 s. |
| NetworkMatch-ef77kgkf | Widescreen rendered Engineering passed both rounds and all five checkpoints in 93.85 s, ten correct-dimension captures. |

## Current limitations

The underlying tactical siege simulation, assault train selection, ladder damage/destruction and individual crew/structure actions remain future milestones. Current capital assault resolution assumes the committed ladder lands intact. Equipment pickup/drop at intermediate route sites, maritime capacity and great-ocean movement remain pending. The current tests use disposable authority-world save data; fresh standalone save/relaunch after construction and transport, rendered mouse-input validation, packaged builds and separate-machine certification remain outstanding. No new balance values, binary content or developer save slots were modified.

## Additional verified results

- NetworkMatch-55ugjxsu: UI changes built in 24.50 s, 79 Unreal fixtures passed.
- NetworkMatch-2ule5d5e: post-layout-fix 1600×900 rendered run passed all five checkpoints in 86.41 s. Visual host and client inspection confirmed coherent modal placement, all construction controls, stock counts, readable baggage and cancellation. Action errors moved to the status and activity panels. A stale reinforcement message observed on the client was traced to routing opening messages by the locally observed phase. Engineering now has its own reliable client feedback RPC and EndActions transient status clears at phase handoff.
- NetworkMatch-jw0krwl1: final 21-action compilation and UHT passed in 58.75 s. 79 tests passed, zero failed/skipped. All 13 Python tests reran successfully.

- NetworkMatch-tr8f0j13: reversed initiative, 35 ms lag, 1% packet loss and 5 ms jitter, rendered at verified 2560×1080. All five checkpoints passed in 84.84 seconds. Ten actual host/client images verified Council navigation, selection and confirmation, baggage cancellation and resubmission, stock and escort data. Both seats spent exactly three actions in both rounds and final equipment and troop inventories agreed. Visual inspection found the centered layout fit both wide aspect ratios with no clipping. The successful render and all earlier pictures remain local under Saved/Diagnostics. The automated button delegates exercise handlers and modal state; physical mouse hit testing remains manual.

- NetworkMatch-frfhler1: original two-round tabletop campaign regression passed all five checkpoints; final troops and grants reconciled.

- NetworkMatch-353in5gw: U02.2.1 natural revolt regression on U02.3 passed all six checkpoints in 756.54 seconds. Capital defence completed with two guard points lost and eight survivors; the neutral assault captured with ten surviving attacker points from eleven origin points, leaving one and scheduling unrest for seat turn three. Both peers matched 29 capital and 15 neutral roll IDs and faces, original factions, grants and final public state. Neither battle was forced to end.

- NetworkMatch-11ltct2i: final five-action test-only incremental build succeeded in 11.81 s, all 79 Unreal fixtures passed without failures/skips. Expanded authority assertions reject excess cargo without mutation, verify actual escorted transport, reject further movement of a just-arrived token, and allow zero-cargo movement while leaving the trebuchet in place. The AI fixture runs two real decision branches: construct a ladder when unsupplied and reinforce the gate when a ladder already exists. A single ladder remains conserved and AI hands over the turn in both cases.

- U023-FinalBlueprints: all 15 relevant Blueprints compiled in memory against the final editor binary. Zero errors and warnings. No packages saved.

## Developer playtest checklist

- Open War Council with a selected capital, navigate holdings, inspect blocked conversion reasons, cancel and confirm. Click the map behind the open modal and confirm no territory selection or action occurs.
- Build and convert equipment through multiple turns, transport with adequate escorts, test zero cargo and confirm the action budget and per-capital limits.
- Save standalone after construction and after transport using disposable slots. Relaunch and verify stock, cargo locks and phase. Test capital assault with 19/20 mobile points with and without ladders and inspect the battle result.
- Repeat with physical mouse input at 16:9 and ultrawide, then on separate network machines. Inspect equipment persistence after natural siege integration when that system is available.

Reproduce the UI scenario: python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --engineering --capture-council 1600x900 --timeout 300. Use --capture-council 2560x1080 --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 for ultrawide. Images are generated only under Saved/Diagnostics.

## Final release checkpoint

NetworkMatch-otxbqqbn repeated both rendered 1600×900 seats against the final editor binary and passed all five checkpoints in 90.72 seconds. The ten actual captures have matching requested dimensions, coherent active-seat notices, readable inventory and baggage controls, and no stacked debug text or stale reinforcement availability. The final automated baseline is 79 passed (51 clean, 28 passed with warnings), zero failed or skipped. Normal and reversed Engineering results, original campaign regression and the natural revolt result are all validated. The external siege fixture uses a supplied resolution; full siege parity and live standalone save/relaunch remain open. Source and documentation alone are published; all user assets, screenshots, configuration and stashes remain local.
