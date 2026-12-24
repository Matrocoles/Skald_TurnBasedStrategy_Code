# U02.8.2.1 Battlefield Readiness

Integration candidate from 2bd209d078eee9acc2c5ff4071d1241fee7b4e32. Keep Four Armies opt-in until the Windows project passes the checks below. Gameplay rules, save schema, legacy faction options and live Legend elevation are unchanged.

## Evidence from the source workspace

Six readiness tests and four catalog tests passed. The catalog generator check and portable FourArmies C++ test passed. Blender 4.3.2 reduced a synthetic 81,920-triangle STL to 44,100, 17,640 and 5,880 triangles, with zero nonmanifold edges and minimum Z of zero on each exported level before FBX serialization. This test produced a portrait. The seven original sculpts, UE 5.5.4, GPU timings, network runs and packaging require local validation.

## Local integration sequence

1. Preserve the existing local working tree, archive, imported assets and saves. Compile UHT, editor and game. Run legacy and flagged regression suites. Check the Blueprint compile status through a commandlet where possible.
2. Run the retry worker using the original archive. It creates a new diagnostic directory and separate Blender processes for IRN-11, KIN-08, KIN-11, RUN-01, RUN-02, RUN-06 and RUN-11.

       python Scripts/retry_four_armies.py --archive "M:/Skald Fighters - Current.zip"

   Use --blender with the installed executable path when needed. The old worker could reject a successful fourth pass without measuring it. The new worker measures every reduction, increases headroom on stalls, and fails after eight attempts. Review results.json, topology, portrait crop, silhouette, thin weapons, UV seams and base contact. No limit was raised. An excessive vertical shift requires review. Do not replace a model that fails inspection.

3. Write approved.json in the fresh directory as a JSON array of reviewed IDs. Set the process environment variable SKALD_REVIEWED_ART to its absolute path for the existing import_four_armies_art.py Unreal Python commandlet. Unset the variable afterwards. The importer preserves existing assets. Confirm every derivative and portrait with the strict catalog run.

       python Scripts/test_network_match.py --rules-only --four-armies --require-optimized

   This must fail on a missing portrait, a fallback mesh path, a missing LOD or a level outside budget. Inspect the actual cooked game separately.

4. Run both original and alternate live pairings. Example alternate run

       python Scripts/test_network_match.py --four-armies --runebound-omenwood --tabletop --menu-flow --observe-sync --capture-dice --camera-check --miniature-preview --legend-hall-check --dice-resolution 1600x900

   Repeat at 2560x1080 with --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5. Remove --runebound-omenwood for the old pairing. Confirm the two faction IDs and the native bindings on both peers, lobby, attack, dice, handoff, casualties and campaign return. Review the archived Legend fixture separately from live elevation.

5. Four Armies now uses a single screen-space health bar with a gold selection frame positioned over the model. Check zoom, pan, rotation, overlapping fighters, low HP, selection switching, death, attack previews and click-through. Inspect bases behind foliage. The frame helps locate the selected pawn but does not change foliage geometry. Check one and two simultaneous DX12 processes with stat RHI, stat streaming and stat unit under matched camera positions. Record actual VRAM, streaming warnings and frame times before and after. Confirm the mirrored widget is hidden and the draw budget of each LOD holds at distance. Avoid hardware-independent performance claims.

6. Generate a fresh successful flagged natural revolt and tactical artifact report for each resolution. Close both test peers. Use the report directory basename for the following independent standalone processes.

       python Scripts/test_network_match.py --four-armies --tabletop --natural-revolts --tactical-artifacts --timeout 2400
       python Scripts/check_four_armies_relaunch.py NetworkMatch-EXAMPLE --resolution 1600x900

   BattleSave rehydrates the postbattle fixture and creates a fresh automation slot. BattleRestore reloads it. AtlasRestart loads the original fixture, quits and verifies manual deployment in a fresh game in the same process. The expected snapshot checks include fighter identity, wounds, carried kit, recovery, Fate, and selected Legend record and engagement fields. Empty Legend arrays establish cleanup only. Exercise a populated archive separately and retain evidence for both. Verify live custody during battle and after withdrawal. Preserve player saves.

7. Run a fresh cook and packaged smoke test, verifying the actual model and portrait paths. Log all remaining failures, skipped checks, visual issues and separate-machine limitations. Keep the roster opt-in if any readiness checks remain open. Do not publish binary assets or local reports containing private machine data.
