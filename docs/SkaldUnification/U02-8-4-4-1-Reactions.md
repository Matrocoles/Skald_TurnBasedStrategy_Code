# U02.8.4.4.1 | Reactions and Arcane Warfare

Based on Blood, Steel and Sorcery at 3abc4d45c4fce25ef0f7f17c2291b7be48f45e27. This is a candidate for UE 5.5.4 integration. Use Champions protocol 5 on both peers with these launch options.

    -SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions

No default mode, save schema, Legend elevation or asset change. All 22 Kingsworn and Ironfist cards now have code paths behind Champions. This count does not certify individual tabletop effects.

## Rules and state

Volume I covers interrupt timing, reroll limits, feat attribution and the modifier matrix. Volume III identifies KIN-05, KIN-06, IRN-06 and IRN-07. Skwer follows the printed spelling.

- Sweeping Cut follows a full melee attack against an enemy. Decline to try the next legal candidate. Confirm one to consume the choice even if the independent cover check fails. The primary result is staged before this secondary die and its unlock commits afterwards.
- Brace and Skwer snapshot unengaged spears before a voluntary move changes grid occupancy. Contact uses measured base separation and line of sight. On simultaneous entries the order prompt lets the controller cycle candidates, with the last remaining one selected by elimination. Confirming order still requires a separate use decision. Passing on the reaction saves its round use. A lethal reaction stops the queue.
- Wild Magic groups the final spell criticals once per other enemy touching the actual target, including when Friendly Fire redirects the spell to a friendly fighter. Splash bypasses hit rolls, armour and cover. Ward can reduce it. A kill can earn Blood Fury only during the caster's activation and cannot refresh spent Fury.
- The active pawn holds the continuation and the deciding side owns the choice token. The existing timeout passes. AI accepts eligible choices. Server D6 results use the combat stream. The short animated numeric readout for Mend and follow-up rolls is cosmetic and never advances the random stream. It waits behind dice and choice prompts.

## Evidence and limits

Portable C++17 suites ReactionRules, LionIron, ChampionRules, BattleOrders and ClashRules passed with warnings as errors and undefined behavior sanitization. The new tests cover predicates, three weapon profiles, Ward arithmetic, feat categories and Fury limits. The extended Unreal ChampionFramework fixture injects a final critical to exercise pass and Ward resolution. It still needs a local build and execution.

Entry currently uses the committed destination of Move, successful Disengage and Savage Pursuit. Destination traps resolve before the prompt. This does not establish intermediate path interrupts, flight landing, Charge timing, or forced movement rules. No physical reaction dice, bespoke AI prioritization, or new targeting overlay were added. Check that cell coordinates in the prompt are sufficient for duplicate profiles.

## Local integration checks

1. Compile both Win64 Development targets and run UHT, all automation modes, portable suites, Python, catalog checks and Blueprint validation. Verify protocol 4 rejection.
2. Render host and guest at 1600x900 and reversed at 2560x1080 with 35 ms latency, 1% loss and 5 ms jitter. Field unlocked eligible units. Capture ordering, accept, pass, timeout, duplicate, wrong controller, disconnect and round refresh. Verify AI and human handoff after lethal and nonlethal interrupts.
3. Exercise Sweep following miss, failed cover and kill. Verify secondary cover, Gauntlets and Discipline exclusivity, no extra dice, no retroactive unlock and no extra Precision. Test both spear profiles after activation and with multiple entrants. Inspect the result queue and Mend with no overlapping rolls.
4. Exercise multiple critical hits, a dead centre, redirected allied centre, blocked recipients, Ward, simultaneous casualties and a kill during Fury. Compare health, spent flags, feats, artifact drops and casualty totals across peers. Include numeric-only combat.
5. Repeat the previous support and bonus controls with eligible units. Run natural revolt, neutral conquest, withdrawals and campaign return. Verify disposable cold save/relaunch and fresh match reset. Keep prior placement stall, same-map AI comparison, packaged combat and separate-machine validation open until demonstrated.
