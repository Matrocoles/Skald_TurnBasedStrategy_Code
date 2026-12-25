# U02.8.3 — The Art of War, first playable measurement and weapon pilot

Parent 08f0f8b2b3b8d988a9eb49861bece0bd737f4e88. For independent test campaigns only. On each process use -SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar. Keep defaults unchanged. The pilot registers its own network version. Saves retain the existing Four Armies schema and do not record the pilot flag. Use disposable new slots and the same switches throughout a test campaign.

## What to exercise

- Volume I §§1, 3.1, 5, 8, 13 and Volume III supply the dimensions, measurements and printed profiles. The data generator reads both styles of weapon table. The catalog has 44 primaries and eight alternate melee weapons. No profile IDs or base roster stats change.
- A personal basic attack uses the only applicable printed weapon. At 1 inch or less a dual-profile fighter uses melee. Beyond that, engagement prevents shooting at any target. Archers have a 3-inch minimum, mages 2 inches. Intervening distances are illegal. White Mist retains the minimum. Spears can attack at their printed reach without turning that reach into engagement. No manual selector is necessary for these disjoint ranges.
- The server checks geometry before committing an action. Sidearm stats are derived as deltas to retain stat modifiers. Melee-sensitive defence and artifact resolution use the declared mode. Existing numeric and physical dice consume the attack snapshots. The quick stat strip remains the primary stat line. Inspect the matchup panel and hover line for the effective attack.
- Movement uses 10,000 cost units per inch with 3D grid segments. A boundary step is split evenly between the two sampled terrain cells. Entering contact stops further expansion of normal paths unless engagement can be ignored. Ordinary movement, the pendant exception, disengage highlights and AI planning share the step calculator. The existing integer preview rounds costs upward for display. Movement triggers and visual interpolation still need path-level comparison.

## Limits

The first pilot retains grid anchors, collision and binary grid sight. The physical import scale is provisional at 4 Unreal units per millimetre or 101.6 per inch. Inspect actual pitch and heights on every map before changing the default. Bases use horizontal circles and world-X-aligned 75 by 42 mm cavalry ellipses. Planar overlaps yield zero horizontal gap. Movement and deployment do not yet enforce continuous non-overlap or rotated base fit. Verify thin lanes and deployment density. Distances to different levels use the sampled bases. The special unobstructed elevated melee measurement to the target sculpt in §5.1.1 remains open. Grid sight does not measure obscured silhouette area. No subjective cover percentage was invented.

Still open are partial cover and friendly fire, Frenzy splits, Mounted Momentum, Knockdown exceptions, exact path and reaction timing, full terrain/flight/climb handling, non-attack proximity effects, siege targets and the ability conversion. Ability-specific override attacks retain their existing behavior. AI target gathering and approach checks use the new rules, while some threat and movement heuristics still count tiles. Full tabletop certification and default enablement remain deferred.

## Source checks completed

    python Scripts/generate_weapon_profiles.py --check
    python Scripts/test_printed_weapons.py
    g++ -std=c++17 -Wall -Wextra -Werror -pedantic Tests/PrintedCombat.cpp -o PrintedCombat

Run the resulting executable. Three Python tests passed. The C++ test passed 44 profiles, 52 weapon entries and 1,936 ordered footprint pairs including off-axis oval tangencies. These tests do not execute the Unreal adapter. The UE fixture Skald.FourArmies.PrintedCombat exercises snapshots, deltas, thresholds and 936 fixed-face combinations and still requires a local run.

## Windows integration

1. Preserve the local workspace and content. Build UHT, SkaldEditor and Skald Win64 Development with UE 5.5.4. Resolve source and Blueprint errors. Run the legacy tests, previous Four Armies suite, all portable and Python suites and the new pilot fixtures.

       python Scripts/test_network_match.py --rules-only --four-armies --art-of-war --require-optimized

2. Run the original and alternate pairings with new campaigns. Example commands

       python Scripts/test_network_match.py --four-armies --art-of-war --tabletop --menu-flow --observe-sync --capture-dice --camera-check --miniature-preview --dice-resolution 1600x900
       python Scripts/test_network_match.py --four-armies --art-of-war --tabletop --menu-flow --observe-sync --capture-dice --camera-check --miniature-preview --runebound-omenwood --reverse-choices --dice-resolution 2560x1080 --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5
       python Scripts/test_network_match.py --four-armies --art-of-war --tabletop --natural-revolts --tactical-artifacts --timeout 2400

   Repeat both orders and sizes. Verify the pilot startup marker on both peers, authoritative attack markers, synchronized dice, withdrawal, return, artifact custody, AI completion, same-mode save and fresh reset. Verify refusal of a non-pilot Four Armies client. Inspect shutdown and retry logs individually.

3. Create controlled on-grid tests for each archer and mage. Check just below, at and just above each bound, a second enemy engaging the shooter, obscured bases, a three-inch spear and a White Mist cap. Compare highlights, preview, legal click, actual dice count, effective POW/ARM, wound values and artifact interaction. Verify rejected attempts spend no action, roll or item. Test terrain transitions, diagonal costs, path stops and AI routes. Check one-inch melee is reachable on each map. Capture both views and report disagreements and provisional assumptions. Keep evidence and binary assets local.
