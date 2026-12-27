# U02.8.5 | The Trials of Champions

Development candidate from Omenwood integrated 7b92421be8c348fb01ad72b036f8420a4f609ccc. Keep Champions opt-in. No change to save format, network messages or Legendary Warrior elevation. Use identical binaries on both seats.

## Round 39 investigation

The old replay driver discarded occupied friendly cells and required a restable footprint at every intermediate anchor. FighterPawn permits friendly transit and checks resting clearance separately. The driver also scanned a square based on FateMovement instead of the measured cost and NormalAllowance. Production AI searched toward a single target. These differences are confirmed in source. The exact failing map state was not available here.

Champions now searches backwards from legal attack anchors against all live enemies on the grid, then forwards within the current movement budget. It ranks reachable stopping positions by remaining cost, spent cost and stable cell order. A route can start by moving away from an enemy. The final candidate must pass MeasureMove. Command execution still goes through the normal gameplay path. Failed driver destinations expire on round changes. No extra actions, forced results or watchdog extensions were added to natural play.

Distances are estimates based on present occupancy, the current allowance and current Pendant availability. They cannot guarantee passage on a later activation. A position with no connected firing or melee anchor can still stall. Measure the cost of evaluating all anchors on densely populated boards. Production and driver still have different activation and attack policies.

## Local integration

Build UHT and both UE 5.5.4 Win64 Development targets. Run all existing automation suites and catalog checks plus Tests/TrialRoute.cpp and Scripts/test_champion_trials.py. Confirm the earlier 97 default, four measured and four Champions tests still pass. Inspect Blueprint status and rendered evidence separately.

First rerun the U02.8.4.6 natural chain with the previous arguments, map and seed where available. Require the withdrawal battle to finish, both armies and carriers to reconcile, the resulting snapshot to survive a cold launch and a second new match to start clean. Retain failures. Reproduce on a populated production AI board too.

Review Report.json observation.routes and full [TrialRoute] lines in both logs. Driver=1 identifies test commands and Driver=0 production AI. Before=-1 means disconnected or absent goals, Before=0 means a current attack anchor. After=-1 means no destination passed. Compare Goals, Accessible, Contacts, Checked, Rejected, Block and AP to movement previews. Block is the last preview result, with -1 for no preview. Budget and costs use 10000 units per tabletop inch. A selected destination is not proof of an acknowledged movement.

## Controlled Argoth smoke scenario

From the repository root, run with the existing local engine arguments as needed.

    python Scripts/test_network_match.py --tabletop --four-armies --art-of-war --champions --observe-sync --capture-dice --camera-check --trial-pair runebound-omenwood --trial-fighters RUN-01 OME-04 --dice-resolution 1600x900 --timeout 600

Repeat with --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 and change the resolution to 2560x1080. Host and guest order stays fixed when initiative changes. The isolated camera fixture adjusts local test territory budgets for one fighter per side and checks both friendly and enemy identities on both peers. It inherits smoke placement and forced conclusion. It is unsuitable as evidence of natural approach, ability activation, campaign or save correctness. A lethal opening may end before all smoke checkpoints.

Use --trial-pair with kingsworn-ironfist, kingsworn-runebound, kingsworn-omenwood, ironfist-runebound, ironfist-omenwood and runebound-omenwood. Either seat order works. Optional --trial-fighters takes two faction-matched IDs in seat order, KIN, IRN, RUN or OME with suffix -01 to -11. Omit exact profiles on natural runs. Keep existing --support-hud and --clash-response fixtures separate. Retry decline and timeout from the previous milestone and confirm each actually reaches its prompt.

## Evidence boundary

Portable C++17 warnings-as-errors and UBSan passed the deterministic scenarios and 1000 seeded directed boards against an independent all-pairs calculation. Five Python tests passed including all 44 catalog IDs, 12 seat orders, invalid inputs, missing peer evidence and diagnostic parsing. Unreal compilation, actual seat selection, replication, all unique effects, numeric-only multiplayer, performance and packaged combat remain local verification work.
