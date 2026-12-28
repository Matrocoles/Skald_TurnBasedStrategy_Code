# U03.0 — The Living Battlefield

Base commit 6c4949ce1fcfed1cc9cf06915112bc504c68c55d. Source candidate for UE 5.5.4.

## Player-facing changes

* A Development game executable launched without flags requests the optimized Four Armies roster, Art of War and Champions. Start a new campaign. Check the four factions and 44 profiles. Verify FourArmies=1 ArtOfWar=1 Champions=1 in the startup log. EditorDefault=0 is expected outside the editor. Explicit pilot flags retain their existing dependencies. -SkaldLegacy wins over positive flags. Editor automation, dedicated servers and Shipping retain their previous default policy. An explicit full pilot on a dedicated server is required to match the Development game preset.
* Hover in normal Move mode on the compact HUD. A mint path and gold destination diamond follow the camera. The readout shows inches travelled, MOV cost and unused allowance for this action. Confirming a shorter Move ends that action. No movement banking, extra actions or changes to Legendary elevation.
* Measured interpolation follows the approved anchors on authority. At 600 cm/s a 500 cm path takes about 0.51 s before frame quantization. Duration is bounded between 0.12 and 0.82 seconds. Remote simulated proxies use existing replicated movement. No client path is trusted.
* The search settles cheapest paths first and preserves discovery order on ties. Highlights use the same normal Move legality checks as confirmation. Traversing an ally remains distinct from resting on one. A ready Pendant broadens highlights. The server tries ordinary cost first. Reactions can shorten the approved path.
* Static and obscured cells now block the swept printed ellipse. This also affects the battlefield survey and measured approach edges. Existing terrain classification and 101.6 cm/in calibration remain provisional. Art of War network version is 3. Rebuild both peers.

## Scope

This is still an eight-neighbour graph with cell-aligned stops. Continuous arbitrary landing, geometry-driven surface classification, exact subcell terrain lengths, true free movement, jumps, Charge and flight are outside this patch. A future free-placement change needs continuous occupancy, range, AI, save and replication support together. The path is an overlay, not an occlusion test. The hover cache refreshes within 150 ms. The movement cap and pathfinding cost need live profiling.

## Evidence and local gates

Portable C++17 tests LivingRoute and BattlefieldRegions passed with GCC and undefined behaviour sanitizer. LivingRoute compared 1,200 directed graphs with exhaustive relaxation, including 30,000 destination checks. It covers weighted detours, budget limits, terminal contact, blocked corners, tangency, duration and preset policy. These tests do not run Unreal.

1. Build both Win64 Development targets, compile Blueprints and run all existing portable, Python, catalog, default, Measured and Champions regressions. Add Tests/LivingRoute.cpp to local suite discovery if necessary.
2. Test normal PIE and a freshly cooked packaged game without gameplay flags, then -SkaldLegacy. Verify actual roster, optimized assets, lobby and first tactical match. Check mismatched protocol rejection and legacy save compatibility without overwriting user saves.
3. Render host and guest at 1600x900 and 2560x1080. Check the ribbon with camera rotation, zoom, HUD scaling, pointer exit, order picker, attack, dice and withdrawal. Verify path and endpoints with large bases, narrow gaps, diagonal corners, ally pass-through, enemy contact, elevation, difficult terrain, Pendant and Iron Hedge. Check repeat clicks never spend a second action during motion. Inspect remote interpolation under latency.
4. Repeat Skald.ValidateBattlefield and the U02.8.5.2 Forest Camp campaign runs, including reversed emulation. Record selection and hover frame time, route search, time to contact, movement durations, withdrawals, reconciliation, cold restore and fresh setup. Retain watchdogs and report unreachable regions. Do not mark continuity passed without completion.
