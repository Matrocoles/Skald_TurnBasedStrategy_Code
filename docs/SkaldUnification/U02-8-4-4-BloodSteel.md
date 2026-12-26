# U02.8.4.4 — Blood, Steel and Sorcery
## Support and earned orders

Source candidate based on 642cbd57db1f7efa833e745b5d4e5e02879ac517. Integrated Clash remains the last Windows checkpoint. Use -SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions on both peers. Champions protocol 4 requires a rebuild. Keep the defaults and Legend elevation unchanged.

Volume I §§4.1, 4.1.1 and Volume III KIN-10, KIN-11, IRN-08, IRN-10, IRN-11 and FAC-IRN-001 govern this pass. Support is available before unlocking a unique ability. The controller validates ownership. Authority checks active fighter, battle, activation stamp, roster membership, flags, distinct recipients and geometry before accepting commands.

## Live acceptance matrix

Use the real HUD controls on each peer, then replay rejected or stale requests. Verify replicated HP, AP, flags, maximum HP, costs and subsequent activations on both peers. Keep the isolated numeric-only run separate from physical dice.

| Action | Required observations |
|---|---|
| Support, Mend | Test all four healers, exact 3 inch boundary, partial visibility, hidden, engaged source and engaged recipient. Confirm a full-HP target still spends receipt and source usage. No resurrection, self-heal or double Mend. |
| Sanctuary | Unlock before Mend. Check even and odd half-HP thresholds and capped healing. |
| Blood Covenant | Compare Confirm and Enhance. With 3 HP leave the Shaman at 1 before rolling. Reject at 2. No mitigation, feat, refund or restored troop points. |
| Inspire | Use Next target and Cycle second for one and two distinct non-Morale allies. Verify out-of-range, self, blocked and already-inspired rejections. Extra die commits before cover and redirection. Recheck after musician death. |
| Courage / Rhythm | Enhance only the first ally. Fire a ranged weapon then a melee sidearm during the same round. Only the shared die should be consumed by the first attack. Check two normal hits, critical exclusion and combination with momentum before defensive reductions. |
| Blood Fury | Kill with first or second normal attack. Choose another legal enemy from Blood Fury. Verify no AP spend, no second award after bonus kill, and newly earned feat eligibility. Test after the second normal action with zero AP on the guest. |
| Savage Pursuit | Unlock before a kill, retain while engaged and use when free. Select Savage Pursuit then a destination cell. Check 3 inch path budget, terrain, engagement, no AP cost, invalid cell, no second move, activation expiry, and independent coexistence with Blood Fury. |
| AI and lifecycle | Exercise real AI healing, two-target Inspire and free attack. Verify no stalled zero-AP loop. Test same-profile duplicates, wrong side, repeat RPC, previous activation stamp, round reset, result travel, disconnect and fresh match. |

Support picks are shown by name, HP and grid cell. Enhance selects the first recipient for the optional musician effect. Mend uses the server combat stream and a result notice. It has no separate animated physical roll yet. Inspect UI at 1600×900 and 2560×1080 including printed stats, no occlusion by ability or withdrawal buttons, turn transitions and keyboard cancellation. Check click-through while the selector is open. Target visibility and terrain use the current measured battlefield approximations. Knockdown and siege restrictions depend on actor tags and still need integration with future siege systems.

## Validation and scope

Passed four GCC C++17 standalone suites with -Wall -Wextra -Werror -pedantic -fsanitize=undefined. BattleOrders checks all eight support roles, 32768 flag combinations, healing boundaries and normal-hit ordering. LionIron validates 18 wired unique profiles. ClashRules and ChampionRules passed. Extended Unreal framework assertions still need local execution.

Run UE 5.5.4 UHT and both Development targets, all default and opt-in Unreal suites, portable and Python suites, catalogs and Blueprint checks. Run both faction pairs through normal and reversed multiplayer with 35 ms latency, 1% loss and 5 ms jitter. Repeat revolt, neutral conquest, withdrawal, reconciliation, cold saves and fresh reset. Replay the round-13 map with fixed seed and starting positions, then collect production AI traces separately. Preserve diagnostics for unresolved failures.

This pass covers full personal attack kills. Charge, splash and secondary triggers are pending. AI pursuit planning, multiple-target Frenzy allocation, dedicated support animation, siege transitions, live multiplayer, same-map approach analysis and packaged rendering are unverified. Sweeping Cut, Brace, Skwer and Wild Magic remain preview-only. They require interrupting movement or extending attack resolution before releasing casualties and activation ownership.
