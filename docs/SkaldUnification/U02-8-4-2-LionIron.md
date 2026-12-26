# U02.8.4.2 — The Lion and the Iron Fist

First automatic combat effects for Kingsworn and Ironfist. Base 4ad7ff0a5868ec405f735a8a056aeaa1c749a853. This is a source candidate. The integrated U02.8.4.1 checkpoint remains the last reported Windows validation.

Use the same four switches on both peers, -SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions. Champions uses a new network GUID. Keep the mode opt-in and Legendary Warrior elevation disabled. Rebuild both peers.

## Acceptance cases

Earn the feat first, verify the unlocking interaction uses the old profile, and check the next eligible interaction. Repeat with a locked duplicate on the board. Compare the authoritative snapshot, both HUDs, physical and numeric outcomes, and post-mitigation HP.

| Card | Expected result for the current full personal Attack path |
| --- | --- |
| KIN-01 Shield Wall | One living KIN-01 supporter within unobstructed 1 inch grants +1 ARM even if locked. Two still give one. Spells bypass it. |
| KIN-04 Break Line | Two successful hits on the same surviving enemy reduce its ARM by one for later attacks. Repeat without stacking and clear at round start. |
| KIN-08 Valiant Breakthrough | After 3 inches of actual voluntary path travel, add one damage to the first normal melee hit only. Spend even on failed cover. |
| KIN-09 Raking Dive | After 4 horizontal inches, add one melee die on declaration once per round. Check both grid pitches and difficult terrain. |
| IRN-01 Bellowing Challenge | Reduce incoming enemy melee POW by one on the first eligible declaration each round, including failed cover. |
| IRN-02 Savage Strikes | Five and six are critical. A five stays a five for feats. Verify Gauntlet skips a five, including numeric fallback. |
| IRN-03 Gutter Shot | Add one bow POW through 6 inches, measuring again after redirection. No sidearm bonus. |
| IRN-04 Skull Splitter | Critical wound becomes 8 before artifact and defence effects. Ordinary wound stays 3. |
| IRN-09 Regeneration | At activation start restore one lost HP up to 50. Check no resurrection, no second heal in a round and fresh battle reset. |

Current limits include existing contact geometry and the provisional 101.6 units per inch. Shield Wall checks living KIN-01 allies only. Standing state, mixed-faction support, special landings, structural combat and secondary attacks need separate integration. AI shares attack resolution. Its scoring has no new tactical planning. Rolls redirected to allies can change the original preview.

## Art and verification

Optional local file Content/SkaldHUD/SkaldLionIron.png, 1536 by 1024, SHA-256 6baf13a956b9310debab5a956fbb3016b6f4a8babf281b68526adce12450dc21. Six columns, four rows. Tiles 0 and 12 are reserved faction emblems. The following eleven tiles in each half follow the printed numbering. Verify fallback with no PNG and verify UFS inclusion locally. Inspect friendly and enemy sheets for active, spent, locked and preview labels and scroll retention.

The two portable tests Tests/LionIron.cpp and Tests/ChampionRules.cpp passed in C++17 with GCC warnings as errors and undefined behaviour sanitizer. Checked the 22 card names, limits and rule paragraphs against Volume III. Extended Skald.FourArmies.ChampionFramework with Unreal snapshot and die assertions. Unreal compilation, automation, rendered gameplay and packaging remain pending.

Run UHT and both Win64 Development builds, all default and flagged Unreal tests, all portable and Python suites, catalog generation and Blueprint checks. Exercise the actual lobby with normal and reversed initiative, both faction pairings, 1600×900 and 2560×1080, plus 35 ms latency, 1% loss and 5 ms jitter. Reject a previous Champions client. Check natural revolt, neutral conquest, withdrawal through reconciliation, cold relaunch and same-process fresh match. Capture both peers' flags and dice as well as feat masks. The previous network driver checks awards alone for Champions.

## Next work

Thirteen unique abilities remain previews. KIN-02, 03, 05, 06, 07, 10, 11 and IRN-05, 06, 07, 08, 10, 11 require optional choices, movement interrupts, support or splash resolution. Steadfast Discipline and Blood Fury are also pending. Do not spend optional effects automatically for human players. Hold the Line and Fate unlocks retain their previous limitations.
