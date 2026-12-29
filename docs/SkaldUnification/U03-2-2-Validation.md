# U03.2.2 — The Battlefields of Skald

## Scope and reproduction

The candidate `8470a71c324a49a352ee35893b11c2a01eb9680e` has the verified single parent `a65f06cfd789084b0d03ebcbd8a47235b5760f84`. Work is on `codex/skald-u0322-battlefields-integrated`. All short evidence paths below are relative to `Saved/Diagnostics/U0322` unless prefixed otherwise. The original working tree contained 485 entries. Maps, captures, full reports, generated files, private save slots and local settings stay out of Git. A source checkout alone does not include the revised boards.

The installed Skald_TM Blueprint defaults in `Inventory.log` select Tundra II, Desert I, Forest Camp, Tundra I, **Arena / Demonstration**, Ruins and Desert II. Revolt overrides also route Wilderness to Desert II, Ruined Town and Town to Ruins, Village to Forest, Fort Defence to Desert I and Harbour to Island. The capital list was empty. Preserve separately configured capital siege maps. The BattleMap fallback is dormant while the configured entries exist. Launching it directly exposed recursive empty battle-state requests on the local controller. The initial process crashed with 0xc0000005. The controller now keeps its outstanding guard through both synchronous refreshes. A fresh direct launch passed on all 44 profiles, 2,304 common cells, one region and no cuts (`9e76e47f44da46309134575c5fda723e`).

## Terrain evidence

Original survey directories begin `d1cbf564`, `7607543b` and `437917bb`. The last contains the successful Arena survey and the separate failed fallback. Final complete run `63eb0d71a1f14b40ba60b5091d6be19c` includes atlas.html, boards.json, review.csv and eight process logs. Its HTML has 80 group panels, 180,480 cell rectangles and 555 cut markers. Review data contains 625 findings across base groups. Inspect group coordinates and traces in the local files. HTML structure and exported data were checked programmatically. Browser interaction remains untested.

Each entry below gives original → selected. Common counts preferred anchors shared by all 44 profiles. Regions is the largest region count for any group. Outside is the union of clear anchors outside at least one applicable preferred region. Cut is the largest number of stands separated from the largest remaining piece by removing one anchor. Half is the minimum final preferred count on either side across groups. These counts are not simultaneous deployment capacities. The rightmost columns show one final worst cut and contacts / routes / waits in a separate 16-pawn exercise.

|Map|Common|Regions|Outside|Cut|Half|Cut x,y|Crowd|
|---|---:|---:|---:|---:|---:|---|---|
|Forest Camp Foundation|1833 → 1833|1 → 1|0 → 0|6 → 6|915|30,33|0 / 15 / 1|
|Ruins B|2151 → 1741|43 → 11|111 → 24|35 → 10|870|31,28|3 / 13 / 0|
|Tundra I|2086 → 2011|60 → 1|163 → 0|48 → 1|989|18,34|3 / 13 / 0|
|Tundra II|1794 → 1768|7 → 1|33 → 0|24 → 2|834|38,13|3 / 13 / 0|
|Desert I B|2001 → 2022|2 → 1|26 → 0|30 → 3|870|47,31|4 / 12 / 0|
|Desert II|1333 → 1333|1 → 1|0 → 0|1 → 1|611|19,34|2 / 9 / 5|
|Island B|2101 → 2095|10 → 1|23 → 0|4 → 1|1042|47,2|4 / 12 / 0|
|Arena|1718 → 1694|14 → 1|41 → 0|3 → 3|819|26,30|4 / 11 / 1|

All eight returned **REVIEW**. No missing half, empty common area, mismatched package, stale result, MarchMismatch or ApproachMismatch was accepted. No maximum movement, vertical tolerance, weapon range, timer, outcome or coordinate exception changed. A trace is evidence of the surface under a stand, not proof of which object obstructs its neighbours.

- Preserve Foundation as the forest control. Its mounted wait warrants monitoring during manoeuvres.
- Ruins retains fort elevations, arches and stair access. Restrict scenic treatment to selected props and tree meshes, preserve walkable rubble, adjust the plate, edge structure and paired obstruction. Draft A left 93 outside. B reduced this to 24. C moved an additional arch but left 27 and a cut of 20, so it was rejected. B sacrifices common anchors. Its disconnected stands include 10 landscape, seven floor, five stair and two other locations. Keep these off deployment paths and review the stair transitions in a future terrain pass.
- Rescale selected snow cliff formations on both Tundras to free the approaches while retaining their ridges. Desert I moves two barricades to free the strand, including the last isolated stand from draft A. Desert II retains its central obstruction and longer flank. Five congested fighters could not advance immediately. Recheck with staggered deployment and sustained play before changing the geometry.
- Island retains the coast, shifts the shoreline cliff by (+125, −100, 0) cm and scales it to 65%. The first draft passed once, then procedural Forest_Cliff_03_C_0 supplied 123 surface samples and isolated 100 anchors (`dea11b03`). Only Island enabled random obstacle spawning. B changes its procedural cliff count from 0–3 to zero on the duplicate, preserving authored formations and small random props. Two isolated retests (`20a8bc4b`, `a9184a7b`) and the full repeat matched for coverage and paths. Random small placements can still vary.
- Arena adds three inset floor supports under plank seams. Its grid is 40×48. The other boards are 48×48.

The development-only probe uses two each of 01, 08, 09 and 03 per Kingsworn and Ironfist side. It places live pawns at legal anchors near central formation slots and checks measured approach and preview paths with VerifyMarch 1 and ApproachFilter 2. Of 128 probes, 23 had immediate contact, 98 a legal advance and seven waited. Both sides started a production AI move on every board. Contact is an available attack, not a hit, and these short probes do not establish sustained AI play, fixture-independent clearance or flight-specific behaviour.

## Rebuilding the private maps

Keep a backup of the originals and existing variants. Reuse the U03.2.1 Foundation recipe where needed. `Scripts/battlefield_layouts.json` pins six master SHA-256s and the individual edit preconditions, transforms and tags. `Scripts/prepare_battlefields.py` checks hashes, expected poses, tree content and cliff generator settings, saves only absent variants and checks source hashes again. Existing targets are retained, so review their provenance and survey them independently. Use the **full editor** for placement services. Draft commandlet attempts at adding the Arena supports crashed. The full editor succeeded. Save-as logged a handled Bounds / VirtualTextureComponent template attachment ensure during authoring. Inspect runtime virtual textures on a fresh machine. Never overwrite a master, or promote a draft based on its name.

```powershell
$editor = 'D:/UE5.5.4/Engine/Binaries/Win64/UnrealEditor.exe'
$project = "$PWD/Skald.uproject"
Start-Process -FilePath $editor -ArgumentList @($project,'-unattended','-nosound','-NullRHI',"-ExecutePythonScript=$PWD/Scripts/prepare_battlefields.py") -Wait -WindowStyle Hidden
python -B Scripts/battlefield_audit.py --editor $editor --layouts --crowd
python -B Scripts/battlefield_audit.py --cook-list
```

Resolve the exact package on authority before multicast in Skald_TurnManager. The replacements are optional for regular measured play. The strict survey and cook list require all selected local files. Ruins, Desert I and Island take `_BattlefieldsB`. Tundra I, Tundra II and Arena take `_Battlefields`. Keep Desert II as authored and Forest Camp on `_Foundation`. The local master inventory is in masters.csv. The six variants were built incrementally, not in a single clean-room rerun.

## Builds and automated checks

UE 5.5.4 bundled dotnet 8.0.300 and UnrealBuildTool.dll, targets SkaldEditor and Skald Win64 Development with -WaitMutex and -Project, both exit 0 including header generation where required. See *-shore.txt, earlier *-layers.txt and initial logs. XGE reported an inactive licence. ShoreDefault has 70 clean and 31 warning-bearing successes, ShoreMeasured 6 + 1 and ShoreChampions 5 + 2. No failures or unrun tests. The two flagged FourArmies subsets overlap the default 101. ShoreBP checked 19 Blueprints in memory, zero errors or warnings. All 31 portable C++ suites exited 0, 41 Scripts and 23 Tests Python cases passed, and the Four Armies, weapon and Champions catalog checks passed.

The new LayeredCutaways fixture exercised five aligned blockers, the four-layer limit, a pre-hidden actor, repeated updates, switching, deselection and an untagged blocker. WorldStatic and Visibility traces still hit the hidden prop. The camera adjusts only unauthored tactical shadow gamma and leaves the overworld grade alone. The roll tile moved away from the central initiative notice and floating labels avoid the top notice band. Durations are unchanged. These checks do not prove interactive pointer picking or all combat overlaps.

## Matched navigation and frame timing

DX12 editor games, Argoth on Forest Camp Foundation, 1600×900, 60 fps limit, two peers on one machine, no cooking or compilation, VerifyMarch 0. Use the U03.1 paired profile with -SkaldCameraCheck -SkaldTrialA=KIN-01 -SkaldTrialB=IRN-01 -SkaldMarchProfile -SkaldMarchAB and a unique -SkaldMarchProbe prefix per peer. Alternate skald.ApproachFilter 0 and 1. Each row has 12 selections, cold builds and routes. Each hover sample averages 64 previews. Nearest-rank p95 on 12 samples is the maximum. Units are milliseconds, median / p95.

|Peer, filter|Selection|Build|Hover|Approach|Frame interval|Frames|
|---|---:|---:|---:|---:|---:|---:|
|Host 0|2.386 / 3.271|0.261 / 0.435|0.0171 / 0.0308|39.343 / 43.827|16.684 / 19.843|488|
|Host 1|2.673 / 3.797|0.286 / 0.568|0.0224 / 0.0526|23.471 / 35.721|16.681 / 20.953|529|
|Guest 0|1.504 / 2.483|0.247 / 0.918|0.0181 / 0.0323|34.316 / 41.817|16.661 / 18.867|446|
|Guest 1|1.684 / 2.375|0.249 / 0.773|0.0158 / 0.0401|22.600 / 30.081|16.662 / 19.026|551|

`AB/results.txt` and peer logs show 48/48 fresh comparisons matching and 3,072/3,072 valid previews. The filter improved median approach time by about 40% and 34%. Frame p95 rose slightly on both seats. The U03.2.1 guest had nine stops versus 13 here, so do not interpret that cross-revision delta as a matched comparison. Inspected both Handoff and Attack-Late images. The two participants showed miniatures, terrain, local turn context and legible central dice. Ground tint still differs. The two offscreen profiler processes (18932 and 16844) were explicitly stopped after sampling and attack captures, exit −1. They are not shutdown or campaign evidence.

## Rendered continuity and restoration

Reproduce from the repository root. Use fresh report directories and their matching disposable save names. Replace the resolution in the second campaign and append the three packet settings and --reverse-choices. Do not copy an older survey over a new one.

```powershell
python -B Scripts/test_network_match.py --tabletop --four-armies --art-of-war --champions --natural-revolts --tactical-artifacts --warband-chain --withdrawal --forest-chain --foundation --shared-gpu --timeout 4800 --capture-tactical 1600x900
python -B Scripts/test_network_match.py --tabletop --four-armies --art-of-war --champions --natural-revolts --tactical-artifacts --warband-chain --withdrawal --forest-chain --foundation --shared-gpu --timeout 4800 --capture-tactical 2560x1080 --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5
python -B Scripts/check_four_armies_relaunch.py NetworkMatch-dnn8idlu --art-of-war --champions --withdrawal-save --archive-probe --resolution 1600x900
python -B Scripts/compare_battlefields.py Saved/Diagnostics/Battlefields/763BABA5438DCE51A0A2AE8B6E49C855 Saved/Diagnostics/Battlefields/5A3D1A9440F951C719D927AF91532E69
```

Both campaign clients use the editor game runner, DX12 offscreen loopback, optimized Four Armies, Art of War, Champions and MarchTerrain. VerifyMarch 1 and ApproachFilter 2 were enabled during play. The existing driver creates the scenario, then plays battles through gameplay commands. No forced tactical results. These are controlled campaign chains through three battles. They do not certify full conquest, multi-machine discovery or stock menu play.

**Failed normal run** — NetworkMatch-picc1476 without --shared-gpu. At 2,716.9 s, after two returns, three matching survey pairs and 192 resolved attacks, host exited 3 with DXGI_ERROR_DEVICE_HUNG. Guest stopped by runner. Frame 104281 had active RenderVelocities and CaptureConvolveSkyEnvMap breadcrumbs. DRED had no page fault data. Local used 3,182 MB versus 4,079 MB budget at failure despite earlier screen warnings. Neither an allocation failure nor a specific shader defect was established. No navigation mismatches. Preserve the logs for GPU investigation. The new optional launcher setting uses medium shadows, GI, reflection and texture scalability on both peers, retains the requested resolution, 60 fps ceiling and unchanged watchdogs. It requires tactical capture and records shared_gpu in Report.json. No default renderer or rule change. A successful retry cannot rule out an intermittent driver hang.

**Passed normal retry** — NetworkMatch-dnn8idlu, 2,847.45 s, player 256 first, script exit 0. Ruins B capital revolt 5 vs 10, Arena populated neutral conquest 12 vs 3, Foundation withdrawal 10 vs 3. Host and client surveys matched 2,304 / 1,920 / 2,304 cells respectively, including all 44 profiles and links (surface CRCs d865bfb5, 903f6aab, abcba521). No MarchMismatch, ApproachMismatch or unconfirmed tactical actions. Identical ordered values for 230 unique network roll IDs, 195 resolved attacks, 15 zero-HP log lines. The separate dice log contains 208 allPhysical=1 and 29 allPhysical=0 annotations. This was not exclusively physical dice. Do not equate HP logs to permanent losses. Source 3 held one of 11 points and sent ten to 7. One fighter returned with the same identity at 15/15, leaving two at source and nine occupying 7. Defenders lost two and withdrew one to 8. Two warband recovery entries. Carrier [3,13,32], capture [3,256,32]. Both sides reported the chain complete. The runner stopped the test peers (process codes 1). These are not clean-exit measurements.

FourArmies-msed22n_ passed BattleSave, BattleRestore and AtlasRestart. The archive probe inserts one controlled archived Legend with two engagements into an in-memory copy before the first save, checks identity, history and snapshot validity through a separate process, and compares restored live fields. It neither modifies the captured source slot nor enables elevation. The restart verifies a new manual deployment in the same process. Multiplayer resume is outside this test.

Inspected both peers' Inspection, WithdrawalEdge and WithdrawalResults images. Initiative values and tile agreed, the announcement remained readable, the defender destination and return-to-origin labels were distinct and the final cards showed opposite outcomes with the same accounting. Arena looked particularly dark with default test settings. At medium settings the floor was more visible but there was still low contrast on unlit miniatures and the active-item panel and dice frame touch at the centre. The Forest images show visible fighters and highlights. The brief missing WorldMap initialization messages recovered on travel. No screenshot sequence proves all input and transient exposure states.

**Passed reversed run** — NetworkMatch-4hi3up8m, 2,648.24 s, player 257 first, script exit 0. Emulation 35 ms, 1% loss and 5 ms jitter. Ruins B revolt 5 vs 10, Tundra II neutral action 12 vs 3, Foundation 11 vs 3. Three host/guest pairs agreed at 2,304 cells each and 44 profiles, surface CRCs d865bfb5 / ccfe9599 / abcba521. No MarchMismatch, ApproachMismatch or unconfirmed tactical actions. Both logs contained the same 236 unique roll IDs in order with identical values, 243 physical submissions and no numeric recoveries in host dice logs. 206 attacks resolved, 13 zero-HP lines. Of 12 points, one held at 15, one returned to 15 with the same identity at 14/17, one died and nine occupied 10. A defender reached 9, two died. Four warband recovery entries. Carrier [15,13,32], capture [15,257,32]. Both test processes were stopped by the runner after success. FourArmies-ol_r0z77 passed all three cold and reset stages at 2560×1080. Both relaunch logs recorded Cold=1 and one matched Legend for the populated seat.

At ultrawide the Inspection images showed a bright snowfield and readable HUD on both local peers. The initiative tile was clear of the announcement. WithdrawalEdge showed movement options and formed miniatures. WithdrawalResults showed guest victory and host defeat with matching casualty counts. No sky-only frame in these samples. This did not reproduce the previous ultrawide Desert lighting under the same camera, so that exact case remains open.

**Dice investigation** — The 29 normal non-physical submissions all began physical and exhausted two retries in the second engagement (Arena). The failed run had two such cases on Arena. The reversed run used Tundra II instead. The manager simulates far above terrain at Z=50,000 and the inset supports are below the floor. There is no evidence of a direct support collision. Capture verbose LogSkaldDice with die pose, rest and escape status, Chaos and frame timing in a matched Arena-only reproduction before attributing a cause. Network roll events and manager submissions are distinct log scopes. No dice, timeout or recovery changes.

## Fresh stock package

BuildCookRun succeeded in 993.34 s. All 3,955 packages cooked, zero errors, nine Interchange pipeline mount warnings. This is a fresh local Development stage. StagePath.txt points at the private root. The local Container.csv from UnrealPak and MapHashes.json show all 20 requested map export bundles and no rejected battlefield drafts. Staged and built game binary SHA-256 `4c5eb0a8cc0f38c9e52c8283c257bb9fd3fe6722c6092e1de5dedf0982441e55`. The 17 original inventory hashes and the separately checked Arena master matched. Original stash b59cc198 and all 485 earlier status entries retained.

```powershell
$ue = 'D:/UE5.5.4/Engine/Binaries'
$dotnet = "$ue/ThirdParty/DotNet/8.0.300/win-x64/dotnet.exe"
foreach ($target in 'SkaldEditor','Skald') {
    & $dotnet "$ue/DotNET/UnrealBuildTool/UnrealBuildTool.dll" $target Win64 Development "-Project=$PWD/Skald.uproject" -WaitMutex
    if ($LASTEXITCODE) { throw "Build failed for $target" }
}
$out = Join-Path $env:TEMP ("Skald-U0322-" + [guid]::NewGuid())
$maps = python -B Scripts/battlefield_audit.py --cook-list
if ($LASTEXITCODE) { throw 'Check private maps' }
& $dotnet "$ue/DotNET/AutomationTool/AutomationTool.dll" BuildCookRun "-project=$PWD/Skald.uproject" -target=Skald -platform=Win64 -clientconfig=Development -skipbuild -cook -stage -pak "-map=$maps" "-CookOutputDir=$out/Cooked/Windows" "-stagingdirectory=$out/Staged" -nop4 -unattended -utf8output
& "$ue/Win64/UnrealPak.exe" "-ListContainer=$out/Staged/Windows/Skald/Content/Paks/Skald-Windows.utoc" "-Csv=$out/Container.csv" -unattended
```

Two sequential runs with fresh user directories used the same staged Skald/Binaries/Win64/Skald.exe without a map URL, gameplay flags or test driver. Launch arguments were `-windowed -d3d12 -ForceRes -ResX=<width> -ResY=<height> -nosound -unattended -UserDir=<unique> -abslog=<unique> -seconds=60`. Both reported EditorDefault=0, FourArmies=1, ArtOfWar=1 and Champions=1. See Stock.txt, StockWide and StockUltra. Elapsed seconds below use OS process creation to LoadMap complete, creation to engine initialization, first logged exit request to log close, and first exit request to process exit.

|Run|PID|Lobby|Engine|Shutdown to log close|Shutdown to process exit|Exit code|
|---|---:|---:|---:|---:|---:|---:|
|1600×900 first|23304|22.976|24.434|2.526|11.866|0|
|2560×1080 warm|18244|4.287|4.886|0.683|12.720|0|

OS exit lagged log closure by 9.34 and 12.04 s. Both finished inside 30 seconds after an engine-timed exit. Cold caches and different display sizes confound the launch difference. This does not isolate the delay to a module or verify a menu-triggered quit after battle. Collect an OS thread-exit trace if it recurs.

## Open acceptance gates

The Windows input helper failed to start with OS error 3 even after retry and reset. Standard menu-to-menu multiplayer, manual orbit, hover behind layered scenery, zoom and click-through, separate machines, and live stock shutdown after a populated battle remain **blocked / unexecuted**. The local matches above do not substitute for them.

1. Use the entire same private Staged/Windows directory on both PCs. Compare SHA-256 for every file under Skald/Content/Paks and the game binary. Never mix a Git-only checkout with the private map build.
2. Launch Windows/Skald.exe normally, without a URL, timer, pilot or driver flags. Host a new disposable game at 1600×900. Join from the lobby browser at 2560×1080. Pick different canonical factions and ready both seats. Confirm matching starting territories and active player.
3. Deploy mixed bases. Orbit and zoom through overlapping tagged foreground props. Select, preview, cancel, switch, target an enemy, deselect and withdraw. Confirm restoration on both peers, including campaign return. Confirm the same target restrictions before and after the cutaway. Check shaded Arena and Desert scenes and simultaneous damage labels. Check for visible fighters and initiative during the guest's first wait.
4. Finish combat through normal decisions. Compare actual dice faces, HP, casualty totals, artifacts and ownership. Quit using the menu and record request, log-close and process-exit timestamps. Swap roles and repeat. Investigate long AI engagement on Desert II and the Ruins stair pockets separately.