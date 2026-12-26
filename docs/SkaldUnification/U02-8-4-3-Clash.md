# U02.8.4.3 — The Clash of Champions, first integration

Base bfbf331aeacba1a087357d0be7d1f80bc37b32a1. This is an opt-in source candidate for UE 5.5.4. Use -SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions on both peers. Rebuild both peers. Champions network version is now 3. Keep live Legendary Warrior elevation disabled.

## What to exercise

The server holds a single choice on the resolving fighter, sends a one-use request to the deciding controller and accepts only that controller's matching reply. AI accepts eligible offers. A human can use the ability or pass. The provisional 45-second timeout passes so a disconnected owner cannot hold combat indefinitely. No eligible player controller or HUD also defaults to pass. Check cancellations, expired replies, duplicate clicks, wrong-side replies and leaving battle with a choice open. Confirm the activation cannot advance during the pause.

| Trigger | Expected outcome |
| --- | --- |
| KIN-03 stationary bow | Accept adds one die before cover and redirection. Passing preserves use. Move or successful Disengage first blocks Volley Shot. |
| IRN-05 normal Move while unlocked | Accept Brutal Momentum before melee. First normal hit gains one damage. Critical wounds stay unchanged. Check all misses and cover failure still spend it. |
| Kingsworn personal melee miss | Steadfast Discipline works before feat unlock. Reroll one eligible failed die once per round. Gauntlet replacement cannot be rerolled. |
| KIN-02 final melee critical | Battle Flow offers one extra die. Its critical can qualify again. Cap two extra dice per pool. Verify Precision and the final result recap. |
| KIN-07 positive incoming damage | The defending player gets Arcane Ward after artifact mitigation, before health deduction. Reduce total by one once per round. Test zero remaining damage. |
| Simultaneous feat unlocks | Both notices wait for the physical viewport and active resolution to clear and appear in sequence when the command hint is free. |

Use both actual humans and the editor driver. In development automation builds the SkaldNetworkMatch client auto-accepts offers through the RPC. Add -SkaldDeclineClash to that peer to exercise pass. This does not validate physical button input. Compare [Clash] lines, final faces, costs, HP, feat masks and replicated spent flags. Bonus and replacement faces use the authoritative combat stream and the final result pool, without a second physical throw.

## Approach and regression

The previous round-21 first contact was a driver observation. The reverse route now costs forward movement through terrain, avoids moving through new engagement, uses Fate movement, and checks Pendant destinations. Inspect [ClashRoute] before/after scores and rejected targets. Production hunting separately checks the selected destination and filters non-improving contact stops. Enable LogTemp Verbose to inspect [ClashHunt]. Record first contact round and repeated cells over multiple seeds. No specific reduction or root cause is established yet.

Run UHT, Editor and game Development builds, the default, measured and Champions suites, portable C++, Python and catalog checks, and Blueprint compilation. Recheck old-client rejection, both pairings and initiative orders at 1600x900 and 2560x1080 with 35 ms latency, 1% loss and 5 ms jitter. Repeat natural revolt, conquest and withdrawal through reconciliation, cold relaunch and same-process reset. Retain local asset changes and the existing stash.

## Evidence and limits

GCC C++17 with warnings as errors and undefined behaviour sanitizer passed Tests/ChampionRules.cpp, Tests/LionIron.cpp and Tests/ClashRules.cpp. Added Unreal framework assertions. Windows builds, replication, human input, artwork layout, timing and packaged gameplay await local validation.

Thirteen unique effects now have source paths. Nine remain previews. Sweeping Cut, Brace, Sanctuary, Courage of the Lion, Skwer, Wild Magic, Savage Pursuit, Blood Covenant and Rhythm of Carnage require additional systems. Blood Fury, shared Mend and Inspire, choice of secondary targets, dedicated reaction artwork, broader movement interrupts, and Ward outside personal attacks remain pending. Current policy offers Discipline on the first eligible failure, and passing Flow ends the current pool's offers. Review these defaults before full tabletop certification.
