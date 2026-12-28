# U02.8.5.2 | Breaking the Deadlock

Candidate from 298fbbf34f550c8f3df3dc02235707044cad1ce4. Keep all local content and pre-existing work. No binary map changes or new siege rules.

## Play in Editor

Rebuild SkaldEditor with the editor closed. Reopen the project normally. Choose Play in Selected Viewport or New Editor Window (PIE), starting from the normal menu level. Use a fresh disposable campaign. No launch flags are required for interactive in-process PIE. Check Output Log for [SkaldPlaytest] EditorDefault=1 FourArmies=1 ArtOfWar=1 Champions=1 and confirm the four faction names, reviewed models, measured attacks and fighter sheets. Optimized meshes still fall back to originals when absent. All needed local assets must be installed.

The editor resolves this mode once at startup before registering network versions. Use Run Under One Process for a first multiplayer PIE check. External -game, server, unattended, commandlets, packaged games and explicit pilot switches retain their own startup behavior. For legacy editor sessions add [Skald.Playtest] with Tabletop=False in the local Editor.ini and restart, or use -SkaldLegacy with no pilot flags. Do not toggle rules mid-session. Legendary elevation remains disabled.

## Terrain workflow

During a PIE tactical battle run Skald.ValidateBattlefield in the game console. The read-only survey logs [Battlefield] and writes local Saved/Diagnostics/Battlefields/<guid>/Group-*.csv. Each file groups fighters with identical base dimensions and printed movement. Review x,y, height, rough terrain, static/obscured/base exclusions and region identifiers. Region -1 is blocked. Spanning means legal rest positions on both deployment halves. Preferred marks the chosen component when all surveyed profiles can share an anchor. The all-roster survey may differ from the actual two-army survey.

Analyze Forest Camp first. Check (47,24), (46,25), their neighboring cells, any diagonal pinches, and links to both starting halves. Compare [ApproachBlocks] with [TrialRoute] and saved .route evidence. Counts describe tested cells and edge queries, not a proof of the cause of a stall. OverBudget counts individual expensive edges. The graph estimates normal traversal using base clearance, sampled height, current scale, printed movement and rough terrain. It excludes transient occupancy, feats and equipment, and conservatively requires a valid stop at each step. Review high-risk cells in the level editor before changing collision or terrain.

Normal Champions deployment prefers a shared region across the actual armies. Legal placement and reservation checks still apply. If the complete armies cannot fit this preference, the original legal deployment is retried with fresh reservations and a warning. Capital assaults and ladder battles keep their existing placement. Future siege maps need explicit zones, wall, gate and breach state. Disconnected regions can be intentional. No terrain is cleared, fighters removed or results forced.

## Local acceptance

Build UE 5.5.4 UHT, editor and game. Exercise ordinary PIE and the legacy override separately. Run regression, catalog, Blueprint and packaging tests. Run the previous U02.8.5.1 natural withdrawal command with --forest-chain in both opening orders, and the unforced variant. Verify full rosters, identical replicated anchors, legal attack contact, actual withdrawals, campaign reconciliation, cold restoration and fresh setup. Exercise crowded mixed bases and production AI. Retain diagnostics and original watchdogs. Review any blocking terrain against the tabletop before making local map edits.

Here, C++17 warnings-as-errors and UBSan passed BattlefieldRegions (64 mode combinations, directed barriers, disconnected and mixed deployment areas, 1000 seeded boards) and TrialRoute (including 1000 directed boards). Unreal, PIE, actual Forest Camp recovery, packaged combat, the original host tick gap and the ultrawide GPU failure remain unverified.
