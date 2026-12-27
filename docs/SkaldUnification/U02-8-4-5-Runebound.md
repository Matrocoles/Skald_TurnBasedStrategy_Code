# U02.8.4.5 | The Runebound

Source candidate based on eb34a7f7c6c9652852e707b76edd91f30ae542c7. Champions protocol 6. Both peers require the same build and launch options.

    -SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions

Legacy default, save schema and disabled Legendary Warrior elevation remain unchanged.

## Artwork

Copy SkaldRunebound.png into Content/SkaldHUD locally. SHA-256 is 004b81717986652365b6a37040a2b2ee40f41da25a0d32ae64df5faee48d4e4d. The square 1254 px sheet is four columns by four rows. Tiles 0 through 10 follow roster order. Tile 11 depicts Fortitude and the last row is decorative. The fighter sheet uses normalized UVs for the eleven unique abilities with a text fallback. Check borders at both resolutions and verify packaging separately. Never commit the PNG.

## Rule mapping and required playtests

Use Volume III FAC-RUN-001 and RUN-01 through RUN-11 with Volume I sections 10.5 and 10.6. Use distinct fighter instances, especially for stacked wards.

| Fighter | Expected behavior |
| --- | --- |
| All Runebound | Ancestral Fortitude is available before feat unlock. Offer once per round on enemy weapon damage above one, including reactions. Declining preserves it. No friendly or splash use. |
| Axe and Shield | Iron Stance requires unlock at activation start and no actual movement. Test forced movement, a failed escape, expiry and a covered miss. |
| Dual Axe | Grudge Hew boosts one normal hit after two enemy hits. Check critical-only and mixed pools. |
| Crossbow | Anchored Shot precedes Friendly Fire and cover. Test acceptance, sidearm, miss and movement before and after. |
| Spear | Iron Hedge checks successive validated grid anchors for entry from beyond three inches. Test passing, AI acceptance, successful Disengage and Savage Pursuit. Only one Move stops. |
| Two-Handed Axe | Cleave the Line needs two hits, contact with the original target and legal axe reach. Check lethal primary, separate cover and no Discipline. |
| Warhammer | Hammerfall penalizes subsequent personal POW through round end including reactions, without stacking. |
| Mage | Rune of Aegis follows a spell hit, including redirection. Cycle other living allies within three inches without sight. AI prefers unprotected engaged allies. |
| Hog Rider | Tusked Impact needs three inches of unlocked movement and a melee hit. Test misses and later shots against the lowered armour. |
| Minotaur | Hornbreaker spends readiness at melee declaration and adds two to one normal hit. Test a critical-only pool and failed cover. |
| Healer | Wardstone follows Mend. Check full HP, normal hit before critical, artifact damage before ward, minimum one, and source death. |
| Hornbearer | Call of the Ancestors enhances the first selected recipient only. Both receive Inspire. Check independent consumption and round expiry. |

## Evidence and boundaries

Eight portable suites passed locally with C++17, strict warnings and undefined behavior sanitization. Runebound, ReactionRules, LionIron, ClashRules, BattleOrders, ChampionRules, MeasuredField and PrintedCombat. ChampionFramework gained editor fixtures for Hedge, Stance, ward lifetime and Call. Unreal compilation, editor fixtures, multiplayer, rendered artwork and packaged validation require the Windows project.

The existing personal-attack pipeline is the scope. Direct artillery, split Frenzy allocation, Charge, flight, siege phase transfer and exact continuous-path timing remain open. Hedge uses the first legal resting anchor with sight, skips occupied transit cells and uses initiative order for simultaneous spears. Existing artifact reductions run before optional Fortitude. Free defender choice of reduction order is still outstanding. AI generally accepts reactions. Verify overlapping offers, activation release and stale RPC rejection. No new live network scenario is claimed.

## Integration

Run UHT, both Win64 Development builds, default, measured and Champions automation, all portable, Python and catalog tests and Blueprint checks. Use eligible fighters in rendered host/guest scenarios at 1600x900 and reversed 2560x1080 with 35 ms latency, 1% loss and 5 ms jitter. Require actual prompts, decisions, damage and replicated spent flags. Rerun the outstanding protocol 5 support and reaction scenarios with the updated build, including timeout, decline and disconnect. Verify physical and numeric paths, protocol mismatch rejection, natural revolt, neutral conquest, withdrawal, artifact custody, cold restore and same-process reset. Preserve prior unresolved gaps and record any scenarios that did not reach the trigger.
