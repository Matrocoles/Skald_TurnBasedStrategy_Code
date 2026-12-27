# U02.8.4.6 | The Omenwood

Development candidate based on b797df6ed92b621a27e47a889354eeb36d61f143. Champions protocol 7 is opt-in. Use the same executable and these switches for both seats.

    -SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions

The legacy default, save format and disabled Legendary Warrior elevation are unchanged.

## Artwork

Extract SkaldOmenwood.png from SkaldOmenwood.zip into Content/SkaldHUD. Verify the extracted PNG SHA-256 against a403011ea3aa5b3cfb5879eddf1e093ab920313c18580d3f0f37cc0a81df63ae. The square atlas has four columns and four rows, read left to right. The first eleven icons match OME-01 through OME-11. Tiles 11 and 12 illustrate Precision and Agility and are reserved. The remaining three are decorative. Keep artwork and renders local. Check missing artwork fallback, every crop, rendered sheets and a freshly cooked package.

## Rules and local validation targets

Use Volume III FAC-OME-001, FAC-OME-002 and OME-01 through OME-11. Check Volume I sections 5.1.3, 10 and 14 for path length, effect expiry and rerolls.

| Ability | Exercise in an eligible battle |
| --- | --- |
| Elven Precision | Offer a failed personal hit before unlock, including Ent. Decline one miss and accept a later one. A replaced die cannot be rolled again. |
| Elven Agility | Multiple Disengage checks at 3+ except Ent at 4+. Failed checks do not spend movement effects. |
| Flowing Guard | Normal movement grants +1 ARM against the next full melee attack. Test a failed cover roll, reaction exclusion and next activation expiry. |
| Dancing Blades | Successful voluntary movement including Disengage readies one extra melee die. Verify activation expiry. |
| Patient Aim | Choose +1 POW before the stationary longbow shot. Test redirection, cover, sidearm and moving later. |
| Counterthrust | Fully missed enemy melee attack can provoke one legal spear die after attacking follow-ups. Exclude no-roll cover failures, hits reduced to zero, a newly earned unlock and knocked-down spears. Test a lethal counter and handoff. |
| Swift Cut | Improve one normal hit after movement. Verify critical-only attacks spend readiness. |
| Reaping Arc | Optional single halberd die after a melee attack including a miss. Target must be within two inches of the primary and within legal weapon reach. Test the dead primary's position and independent cover. |
| Veil of Stars | Spell hit enables an allied recipient within three inches. Force one ranged cover check on the actual recipient after redirection. Test existing cover, concealment, caster activation, death and replacement. |
| Spear Dance | Four cumulative voluntary inches add one die. One normal three-inch move grants separate Mounted Momentum to any of the four cavalry profiles. Check two short moves, Iron Hedge and five dice on a qualifying mounted spear. |
| Grasping Roots | Optional on surviving enemy hit. Slow the next eligible move by two inches, minimum one. Include successful Disengage and Savage Pursuit. |
| Lifewind | Mend adds two inches to the next normal move. Check full HP, Roots, source death, forced displacement and recipient activation expiry. |
| Song of the Hunt | Enhance the first of two Inspire recipients. Test a second distinct reroll alongside Precision, the Gauntlets, missed cover and Friendly Fire. |

## Evidence and open gates

Nine portable C++17 suites passed with warnings as errors and undefined behavior sanitization. They cover Omenwood, Runebound, ReactionRules, LionIron, ClashRules, BattleOrders, ChampionRules, MeasuredField and PrintedCombat. The added ChampionFramework editor cases include controlled paths and injected outcomes. Unreal compilation and all editor fixtures require local execution.

Run UHT, both UE 5.5.4 Win64 Development builds, default, measured and Champions automation, all portable suites, Python, catalogs and Blueprint checks. Confirm actual protocol 6 rejection. Render both peers at 1600x900 and reversed 2560x1080 with 35 ms latency, 1% loss and 5 ms jitter. Use eligible fighters and record decisions, hit faces, costs and replicated round resets. Cover physical and numeric outcomes, pass, timeout, disconnect and wrong-controller requests. Verify campaign return, artifact custody, cold restore and same-process reset. Carry forward Runebound's unresolved Hedge and support probes.

This implementation targets ordinary grid actions. Full Frenzy split allocations, flight, Charge, structural and direct artillery paths, siege transfer, and simultaneous interrupt ordering remain separate work. Distances use the current measured grid and interrupted path anchors. AI uses existing acceptance defaults for optional reactions. A successful portable test does not certify live replication or rendered UI.

## Multiplayer support probe

Run Scripts/test_network_match.py with the existing rendered Runebound and Omenwood Champions setup. Add --capture-dice --support-hud mend --omenwood-support, then repeat with inspire in place of mend. The fixture grants the Omenwood support fighter an unlock on authority. It checks for one enhanced recipient carrying both the base effect and Lifewind or Song on each peer, alongside the expected ordinary recipient totals and two spent orders. Inspect the captures and verify that the enhanced ally is the intended one. Test natural feat acquisition separately. This probe has not run in Unreal here.
