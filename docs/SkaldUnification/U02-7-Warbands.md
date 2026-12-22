# U02.7 • Warbands, wounds and recovery

First development pass based on illustrated Fates commit 474098b0b28fb7044ed046a9bd3a819bc82c14c6.
Rule references are Volume II §§7.4, 11.1–11.4 and FATE-16. Keep the existing illustrated assets local.

## How to play

After a tactical conquest close the battle report and open **Warbands** on the right in Attack. Review individual fighters, casualty costs, artifact custody and recovery. Two fighters with the same profile have different identity suffixes. The latest battle shows the health immediately after combat and the D10 gain. The separate **Marching orders** view shows current survivors across holdings.

Use **Hold at this territory** to exclude a fighter before choosing the usual attack amount. The server fills the exact amount from whole available fighters. If several subsets are possible, hold everyone except the desired fighters and send their combined cost. At least one point must stay at a regular holding and ten at a capital. Once a detachment leaves, the rest are stationed. They cannot rejoin that turn. A three-point fighter cannot be split to leave one point. The AI searches for the nearest feasible amount at or below its proposed commitment.

When The Field Physicians is active, the owner must accept all rolls or replace one eligible roll before recovery is applied. A lower replacement stands. The AI compares the original gain with the mean of the ten possible capped gains. Death is final. Undamaged survivors do not roll simply because an earlier battle left them wounded.

## State and testing

The grid records paid instances at spawn and finalizes the survivor report before battle-end delegates. The resolution carries it across travel. Existing army accounting remains responsible for troop losses. Active campaign seats carry living instances and their latest report. The next march auto-locks the attacker using server profiles and restored HP. At turn end ordinary locks are released. Remaining points can field fresh full-health units without refunding dead fighters. Pre-U02.7 saves lack this history and start tracking at the next actual battle.

Portable development checks passed with 11 C++ executables and 20 Python tests. These include 184,000 order comparisons against exhaustive subsets, integer recovery and synthetic peer logs. They do not exercise Unreal itself.

### Required local checks

1. Preserve local content, configuration, saves and stashes. Build SkaldEditor and Skald Win64 Development under UE 5.5.4, including UHT. Compile affected Blueprints and run the full automation suite including Skald.Campaign.Warband.RecoveryAndMarch. Re-run portable and Python suites.
2. Run the existing natural revolt to populated neutral conquest network scenario with tactical artifacts. Repeat with reversed initiative and 35 ms latency, 1% packet loss and 5 ms jitter. The driver now records individual Warrior lines and compares identities, custody, recovery and occupancy. Exercise SKALD_TEST_FATE=16 and a control run with 30. Clear the variable afterward. An undamaged victory does not prove the optional reroll. Force an eligible wound in a separate controlled test. Verify decline, accept lower, duplicate RPC, wrong seat, old report, AI and pending-decision save/relaunch.
3. Add a live chained attack A to B to C in one turn. Include duplicate profiles, distinct damage and a carrier. Hold a survivor, reject split costs, then march with the exact amount. Verify the new battle skips attacker reselection, the defender can choose, the same IDs and HP spawn, the original kit follows its carrier and no stationed fighter appears. Cover a defended capital with a whole-cost surplus, independent army, empty neutral and defender withdrawal. Check casualty point conservation. Recheck post-conquest save, End Actions fortification, turn rollover and same-process fresh match.
4. Inspect host and client at 1600×900 and 2560×1080. Check modal input, portrait loading, long labels, HP animation, mouse and keyboard, previous/next navigation and the Fate seal. Keep images local. Regress normal campaign, atlas, artifacts, revolts, maritime and save restoration. Publish source and text reports only.

### Scope still open

No local editor or rendered UE verification has been performed for this branch. The new live trace extends the existing conquest case. A full multi-battle chain, capital and manual interaction require local tests. Current tactical combat exposes elimination outcomes. In-battle voluntary withdrawal, failed siege survivors, physical siege phases and failed-landing return voyages require new outcome paths. A future siege phase transition must not invoke final recovery. Delayed fleets remain point-based across turn boundaries. The first uncontested capture without a deployed roster remains point-based. Ordinary identities expire at end turn. Legendary deeds, persistent named reservations (§11.5), cosmetic presets and the other seven reference-only Fates remain separate work. The existing campaign roster and the existing profile catalogue are used. No new models or external artwork are required.
