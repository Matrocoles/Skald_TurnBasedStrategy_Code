# U02.4 | Campaign artifacts

Based on U02.3 at 18be3bc9d33be1e945fd0fea095aa575817c7528. This branch needs UE 5.5.4 integration testing. The U02.3 build results belong to the parent.

Integration results are recorded in [U02.4 validation](U02-4-Validation.md), with fresh compilation, automation, rendered interaction and standalone persistence evidence.

## Playtest route

1. In End Actions, inspect a controlled non-capital with five or more points. Open War Council. From a capital, choose Reliquary and browse holdings. A search uses one of the three actions shared with construction and fortification. The result notice and holding history report the server's final dice and reroll count.
2. Try a second search after a miss. Success closes the site until ownership changes. Two misses also close it. Reinforcing from three points cannot unlock a site that phase. Reinforcing from four can. Leave four points at a searched site, including after a miss.
3. On a later turn, fortify an owned capital from the discovery site with a mobile troop. Cycle through artifacts in Baggage and load the desired subset. Check the manifest before moving. One troop may carry multiple items. Discovery and arrival locks expire on the seat's next turn.
4. At the next opening, finish revolts. Choose Keep all or select individual items and surrender them. Each major gives five points and each lesser three at its holding capital, filling the garrison first. Verify ordinary reinforcement happens once. Keep an item for another turn and repeat after save and relaunch.
5. Capture a holding and recapture it. The allowance resets, the items stay and surrendered items never reappear. Test a full pre-battle withdrawal to another capital and verify the waiting period restarts. Compare a neutral victory with a successful defense.

## Scope and representation

Volume II §10 drives ordinary campaign play. The stable low three bits follow the major table, followed by seven lesser bits in table order. Held and retired masks across the map define the unique pool. Schema 4 preserves them in territory snapshots together with search history, transport orders and opening eligibility. Old saves default to empty artifact state. Only use copies of existing saves for compatibility testing.

The AI attempts one search after construction, includes available artifacts when its movement plan leads to a capital, and surrenders all eligible items. Campaign custody is attached to a troop stack. Full withdrawal takes its items. Partial capital withdrawal leaves items with the garrison pending individual carrier selection. Attacking expeditions do not yet take items into battle. Catalogue abilities are labeled as previews. Fighter assignment, tactical bonuses, drops, pickups, siege recovery, maritime losses and Fate modifiers remain separate work. Search uses a text roll recap.

## Validation

Portable C++17 and Python unit checks run in the source workspace. The artifact model covers all 1,024 discovery masks. Synthetic log tests reject divergent inventories, missing duplicate rerolls and invalid participants. They cannot establish live replication.

On Windows, build SkaldEditor Win64 Development, run the complete Skald suite including Skald.Campaign.Artifact, compile affected Blueprints and rerun U02.3 scenarios. Use the same project, editor and timeout arguments as U02.3 with each additional flag set below.

- --tabletop --artifacts
- --tabletop --artifacts --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5

The editor-only driver scripts dice for two round-two searches per seat. Each seat misses once. The second discovery must reroll a duplicate major. Compare both final inventories, attempts, ownership, closure and unchanged army accounting. The scenario exercises RPCs. Also inspect the UI at 1600×900 and 2560×1080, check modal input and confirm delayed offerings with a remote active player. Test standalone save and restart during selection. Preserve diagnostics locally. Packaged and separate-machine checks remain pending.
