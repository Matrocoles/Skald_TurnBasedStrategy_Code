# U02.8.4.5 The Runebound validation

Verified incoming `8e945ffe37acd2f89c7df75f1e4f64cc91ce5cbf` directly follows integrated Reactions `eb34a7f7c6c9652852e707b76edd91f30ae542c7`. Champions protocol 6 remains opt-in with the Four Armies, optimized meshes, Art of War and Champions flags. Live Legendary Warrior elevation remains disabled.

## Canonical review and integration fixes

Reviewed Volume III FAC-RUN-001 and RUN-01 through RUN-11 and Volume I's effect, hit and interruption timing. The candidate implements the profiles in the measured personal-attack pipeline. Iron Hedge uses a validated grid route and can interrupt a move before it commits. Its simultaneous eligible spear scan uses initiative order. The defender-controlled ordering and exact continuous path, Charge, flight and siege integrations remain open.

Disengage now rejects input during a pending combat continuation. The regression fixture checks that a rejected duplicate movement command does not consume a die. The test launcher can field Runebound and Omenwood support rosters using the normal lock-in command, drive the native picker handlers, capture both seats and require replicated recipient and spent flags. The scenario requires three points per side for Mend or four for two-target Inspire.

## Artwork

`SkaldRunebound.png` was absent from the project, the recursive Downloads search and 158 Downloads ZIP directories. Expected SHA-256 `004b81717986652365b6a37040a2b2ee40f41da25a0d32ae64df5faee48d4e4d`. No PNG was installed. The Build.cs integration now stages the optional file as UFS when present. The source maps RUN-01 through RUN-11 to the first eleven tiles in the four-column grid. The native text-only fallback can load without the file. Actual illustration identity, cropping, UV and package inclusion need the verified atlas.

## Tests

- UE 5.5.4 UHT, SkaldEditor and Skald Win64 Development passed after the runtime fixes.
- Default `NetworkMatch-0zy3w57u` passed 97 tests, Measured Battlefield `NetworkMatch-e03zboyg` passed four and Champions `NetworkMatch-0dm__4gm` passed four on the first integrated run.
- All 24 MSVC portable C++ suites with warnings as errors, 18 Python tests and three catalog checks passed.
- Blueprint commandlet checked 19 assets in memory with zero errors and warnings. No packages saved.

## Rendered support validation

Reversed 2560x1080 Runebound/Omenwood `NetworkMatch-yvfzglm3` passed at 35 ms latency, 1% loss and 5 ms jitter. Both actual picker windows showed two distinguishable recipients with their grid cells, health and confirmation controls. Both peers agreed on the two committed Inspire orders and four recipients. Automation invoked the HUD handlers through reflection. No physical mouse input was used. The first normal Mend scenario `NetworkMatch-u6171j1e` had a one-point defender budget and correctly rejected the two-fighter roster. The launcher was updated to look for a battle both support rosters can afford.

The 1600x900 reversed Mend retry `NetworkMatch-wzr4eyss` passed through both rendered pickers. Both full-health recipients took zero healing and both orders still consumed the action and recipient use. Its screenshots showed a previous numeric result and an unrelated board hint while the picker was open. The follow-up change queues the numeric pulse behind the picker, suppresses the board hint and blocks Move, Disengage, Attack, Withdraw and End Turn while choosing. The test driver attempts End Turn before confirming to verify the picker keeps control.

Normal 1600x900 `NetworkMatch-5b4cs6gj` passed after `NetworkMatch-voi4kga7` stalled before territory IDs converged. Both peers agreed on the physical attack dice and campaign return. The Runebound sheet rendered Iron Stance and Fortitude with the text fallback and no unrelated icon. Loopback renders showed local shader preparation and GPU-budget warnings.

## Campaign and compatibility

Reversed campaign `NetworkMatch-npnvpomd` passed in 3,209 seconds with 35 ms latency, 1% loss and 5 ms jitter. It resolved the capital revolt at site 11, conquered populated neutral site 9, and captured site 20 after both sides withdrew one fighter. Ten fighters occupied the target. The returning attacker went back to site 9 and the defending fighter withdrew to refuge site 22. The peers agreed on the required authority and replicated checkpoints. Both disposable snapshots cold-restored artifact custody and completed fresh deployment in the same process (`FourArmies-292rjcw5`, `FourArmies-csq6ts54`).

The protocol 6 host rejected a deliberately mismatched current-build guest with `OutdatedClient`. This changed the engine NetCL. An actual protocol 5 executable was not used. Physical dice agreement was exercised in the rendered smoke and natural replay. Mend and controlled follow-up fixtures used numeric outcomes. There was no end-to-end numeric-only multiplayer match.

The final Iron Hedge continuation review found that production AI could treat the unresolved choice as a failed Move because the normal action had not yet been spent. AI now waits for movement continuation before evaluating remaining actions. A resumed Move that starts a spear entry delegates completion to that entry path, preventing a duplicate notification if its decision completes synchronously.

## Publication checks and outstanding cases

The final UE 5.5.4 UHT, SkaldEditor and Skald selections passed. The first release link hit a sharing violation from the completed protocol probe. Closing that specific test process released the DLL. Publication runs passed 97 default (`NetworkMatch-_odfe8b_`), four Measured Battlefield (`NetworkMatch-pgtgr3x0`) and four Champions (`NetworkMatch-3emgwfxd`) tests with zero failures or skips. Only the crossbow test setup changed between the last default/measured runs and the final Champions run.

The complete Runebound world fixture exercises Iron Stance stationary qualification, Grudge Hew on a final dice pool, Anchored Shot through a legal crossbow declaration, Iron Hedge acceptance and no-owner pass, Cleave after primary death, Hammerfall, Rune of Aegis, Tusked Impact, Hornbreaker declaration, Wardstone after Mend and the first-recipient Call of the Ancestors choice. Fortitude is checked on an incoming reaction without a feat unlock. The anchored-shot fixture initially lacked the printed crossbow range. Setting it to 13 inches let the real validator accept the test shot and the AI accept the choice. The tests use seeded or staged final effects for the damage cases. They do not certify every attack allocation or decision combination.

Normal 1600x900 `NetworkMatch-ly8llbpn` passed the release Mend probe. It invoked End Turn while each picker was open, then confirmed both orders and observed all spent and recipient flags on both peers. The final captures showed the modal without the queued numeric pulse or board hint. The prior round's result can still appear in the separate status banner above the picker.

To repeat rendered support validation, use `--tabletop --four-armies --art-of-war --champions --runebound-omenwood --capture-dice --support-hud mend`. Switch to `--support-hud inspire` for two legal recipients and use `--reverse-choices --dice-resolution 2560x1080` for the reversed ultrawide case. Both runs used `--pkt-lag 35 --pkt-loss 1 --pkt-jitter 5`.

Remaining work includes eligible multiplayer Hedge and prior reaction prompts with pass, timeout, disconnect, wrong-side and duplicate RPCs, replicated round resets, full movement continuation over Disengage and Pursuit, rendered Blood Fury and Pursuit, and the complete artifact, Friendly Fire and Cover interaction matrix. The previous reaction authority tests reran in Champions mode. New live reaction acceptance and defender ordering were not certified. The campaign replay used the integrated build before the final AI and modal changes. Its snapshots and rendered evidence remain local.

The release reversed 2560x1080 Inspire rerun (`NetworkMatch-t_116r0s`) also passed. Both inspected pickers displayed the two distinct recipients at their grid cells, the End Turn probe left the picker open, and both peers observed both orders and all four recipient flags.
