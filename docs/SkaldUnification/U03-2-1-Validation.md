# U03.2.1 • Battlefield Foundation validation

Reviewed on 28 December 2026. Local evidence lives under `Saved/Diagnostics/U0321`, `Saved/Diagnostics/Battlefields` and the individual NetworkMatch directories. Keep those directories private. The source branch tip was `54a6646f26f85b6a714c2b97bdea851b8e0c17f0`, directly on `967187eef5b3aa8e326157a3d342248e4bfa2e1e`. The integration branch is `codex/skald-u0321-battlefield-foundation-integrated`.

## Integration and regression evidence

- Initial editor build failed in `AGridOverlayActor::GetLifetimeReplicatedProps`. UE 5.5.4's DOREPLIFETIME macro expects the parameter named OutLifetimeProps. Fixed that binding. No engine edits.
- Bundled .NET 8.0.300, UnrealBuildTool, internal UHT, Win64 Development Editor and Game succeeded. Interim camera builds Editor4 and Game2 succeeded. Final production builds Editor6 and Game3 and editor-only driver rebuild Editor7 exited 0. XGE reported an inactive license and used local execution.
- Before adding ReplicatedFootprints, default Skald automation recorded 99 outcomes (68 clean, 31 with warnings). Separate Skald.FourArmies passes measured 5 (4 clean), Champions 5 (3 clean). Zero failed, not run or in progress in each exported index. These are overlapping filters. For example PrintedCombat emits warning-level ApplyPhysicalRollResults messages for controlled dice. SurfaceFrame passed in all three configurations, exercising exact transform and flag round-trip and truncated payload rejection.
- Blueprint commandlet compiled 19 in memory, zero errors or warnings, no packages saved. MSVC C++17 /O2 /W4 /WX 30 portable programs passed. TrialRoute reproduced all 32 original failures unchanged. Those are regression inputs for diagnosing the old board. Replaying them cannot certify new geometry.
- Python unittest discovery under Tests and Scripts and all three deterministic catalog checks are listed below. The campaign verifier distinguishes the original and revised map and requires both peers to stream the correct third battlefield.

## Forest Camp

The master `Content/Blueprints/Maps/ForestMaps/Skald_BM_Forest_Camp_01.umap` has SHA-256 `cce7eadb162fc680f4373e9f47e4b8c74793eea7947b3f4f3e30679e3ccc18f4`. The local sibling `Skald_BM_Forest_Camp_01_Foundation.umap` has SHA-256 `a9e468350026a0287f736f6ae90eea162be91f3efb077143191d0d39a1da5a54`. Supply the same duplicate on every peer and include it explicitly in the cook. Both binaries stay local. In measured play the authority resolves only the exact original package to the revised one when installed, before multicasting the map. A source checkout without it uses the old board. Shipping a server-only replacement would leave clients without a required package.

The 13-cell shelf held the only two attack positions for the old infantry target. Moving the collision surfaces exposed the real ramp beneath the cliff. No land height data, tabletop tolerance, deployment eligibility, range, AP, watchdog or siege rules changed. Three individual cliff actors carry SkaldScenery and SkaldCutaway. They remain physical sight breaks. No landscape or wall was globally hidden.

| Actor | Final position in cm | Scale relative to master |
|---|---|---|
| Forest_Cliff_06_C_254 (SM_Cliff_07) | 2480, −1740, −2350 | 0.48 |
| Forest_Cliff_03_C_276 | 1050, −440, −2410 | 0.53 |
| Forest_Cliff_01_C_317 | −1100, 820, −2220 | 0.62 |
| GridObstacle_CampFiew01_C_3 | 120, −1335, −2240 | unchanged |

The first save-as wrote a loadable draft but reported a handled RVT volume component attachment ensure. Its survey found two isolated cells by the tents. Shifting the central rock and moving the fire 165 cm opened those gaps. Second save succeeded. Do not overwrite a prior duplicate. The published recipe uses the final positions directly from the guarded master. The two-pass duplicate was tested. A single-pass regeneration from scratch remains unverified. Repeat the survey after generation since serialized package hashes may vary.

| Incoming step | Master absolute Z difference (cm) | Revised (cm) |
|---|---:|---:|
| (47,24) → (46,25) | 128.694 | 10.514 |
| (46,28) → (46,27) | 163.325 | 17.810 |
| (47,28) → (46,27) | 153.670 | 8.154 |
| (47,26) → (47,27) | 11.907 | 11.907 |
| (23,32) → (24,33) | 125.097 | 1.186 |

The original group 0 had 32 regions, group 5 had 70. Final static PIE survey `1A5429A046F618E8607EA5874BBDF95E` found one connected region per group for all 44 profiles, including cavalry and large bases. Clear anchors numbered 1,918 for groups 0, 5, 7 and 8 and 1,833 for the other six. The four cells at the old contact and exit positions are in the common region. The three props exclude 81 scenery samples. This measures static reachability, separate from crowding and combat.

### Populated A/B replay

The standalone editor-only `Skald.ProbeFoundation` reconstructs the eleven public anchors in the U03.1 final trace. It requires a disposable, empty, standalone measured PIE Forest Camp with `-SkaldMarchTerrain`. End PIE immediately after the probe. The developer's existing default listen-server PIE was ineligible. Using fresh -UserDir paths gave isolated standalone worlds. No forced campaign outcome.

- Orig11 vs New11, ten KIN-01 versus one IRN-01 at (47,26). Original 0/10 approaching attackers and 30 vertical rejections on the three traced edges in ten diagnostics. Revised 10/10 approaching attackers. This is a direct production query with real pawn occupancy.
- The original defender could exit on this reconstruction. It had two accessible stops, selected (47,27) and spent one action through the production AI movement helper. The new board offered 17 stops and AI chose (47,23). The recorded historical defender failure is not fully explained by the static Z delta. The replay does not reconstruct every previous activation, equipment, trap or timing condition.
- Both PIE probes logged Read=1 Occupied=1 Trap=1 Invalidated=1. Reapplying a frame preserved an occupied trapped cell and changed the movement revision. A connecting guest separately demonstrated the live correction in the original Argoth control at CRC 85d99e24. Its rounded origin and 2,299 height samples changed. The paired surveys matched across 2,304 cells and all 44 profiles and the attack returned to the campaign.

## Performance

Local rendered editor-game peers on the revised Forest Camp, territory 6 → 7, four KIN-01 against four IRN-01, 1600×900 DX12, cap 60, shadows, GI, reflections and textures at quality 1. No compiler, cook or packaging workload. Each seat held its first unengaged fighter at the same origin. ABBA filter sequence repeated six times, 12 samples per filter per seat. VerifyMarch was off on both. All 48 cached target paths matched fresh searches and all 3,072 hover requests were valid. Host had 13 legal stops and guest 9. No cold startup or streaming costs are included.

Milliseconds, median / nearest-rank p95. Select times the controller request, field times a cold local rebuild, hover averages a sweep of 64 cached previews, approach uses TrialRoute TotalMs. Frame is a wall interval at the driver tick during sampling, not GPU timing. Data in `AB/results.txt`.

| Seat / filter | Select | Field | Hover | Approach | Frame (n) |
|---|---|---|---|---|---|
| Host 0 | 2.951 / 4.121 | .396 / 1.057 | .02393 / .05721 | 43.199 / 71.378 | 17.034 / 31.329 (447) |
| Host 1 | 3.354 / 4.741 | .330 / .444 | .01742 / .02394 | 24.685 / 37.869 | 17.175 / 26.763 (512) |
| Guest 0 | 2.228 / 3.755 | .304 / .539 | .02047 / .04221 | 34.666 / 40.790 | 16.629 / 22.139 (481) |
| Guest 1 | 1.464 / 2.704 | .237 / .575 | .01657 / .02911 | 17.536 / 20.254 | 16.688 / 22.002 (537) |

The conservative filter reduced median approach time by about 43% host and 49% guest here. Median frame time stayed near the cap. Host selection rose slightly. Twelve paired observations per mode make the p95 sensitive to a single outlier. These samples predate the guest footprint fix and used the original camera cap. After seeing edge clipping I widened the default measured opening from 3,200 to 3,800 cm and kept the first manual zoom step continuous. The change leaves custom rig limits, manual lock behavior and the legacy opening intact.

## Live campaign and occupancy investigation

The development launcher's controlled campaign seeds strategic situations and lets combat resolve using normal decisions and dice. These are not full conquest matches. Each survey sampled a 48 × 48 grid on both peers. The comparison requires guest host_frame=1, identical world coordinates, float heights, terrain flags, legal cells and traversal groups for the complete 44-profile weapon catalog. The masks describe the static board. They do not guarantee that the live pawns agree.

### Widescreen, before the occupancy correction

`NetworkMatch-6mwztswm`, DX12 offscreen 1600×900, normal order, no emulation, elapsed 3,004.3 s, exit 0. Capital revolt, populated neutral conquest and withdrawal all returned naturally. 215 unique observed roll IDs and value lists matched exactly. The host logged 221 all-physical submissions across all purposes and one recovery after two retries (E9EA52D94D206EF8B8FC84A34C35904F). No MarchMismatch or ApproachMismatch. All three surveys passed, with frame CRCs 37a758ee, c648334b and abcba521. This run used the camera correction, before the final driver and guest occupancy changes.

The 12-point warband sent 11, held one, returned a wounded warrior to site 4 at 11/15 and captured site 5. Site 4 ended at two points and site 5 at ten. One defending point withdrew to 6. Artifact capture tuple [4,256,32]. Both peers recorded the same final campaign and the editor runner passed recovery, custody and return checks. `FourArmies-_clq34y_` passed BattleSave, BattleRestore and AtlasRestart using only the isolated post-withdrawal slot. Its Legend list was empty.

### Reversed ultrawide failure and corrective work

`NetworkMatch-j8j6lbwt`, DX12 offscreen 2560×1080, reversed, 35 ms / 1% / 5 ms. First survey passed. The tactical watchdog stopped the capital revolt on Ruins_01 at round 28, last combat round 24. This occurred before the neutral battle or Forest Camp. Both peers agreed on three living fighters at (19,22), (18,24), (47,22). The guest nevertheless counted 14 occupied obstacles and the host counted one enemy. Replaying Client-Approach-12.route and Host-Approach-09.route reproduced both failures. These are additional to the 32 U03.1 tapes.

The IRN-01 anchor 1103 at (47,22) had passable steps to (47,21) and (47,23). SM_Composition_4X5_6 rose 500–591 cm immediately to the west. The south outlet (47,24) was clear in the host terrain and absent from the live fighter list, but marked impassable in the guest recording. The diagonal from (47,23) to (46,24) failed its corner check. Many old deployment anchors at X=0 and X=47 were still blocked. The server's terrain data cannot repair this separate occupancy state.

- The client used SetOccupied on spawn while CurrentCell replicated without a notify. Authority-only moves cleared only the server’s old footprint. Measured guests now maintain a separate union of living replicated footprints, refreshed on anchor, footprint, life, streaming and removal events. This preserves non-fighter dynamic reservations and traps, supports out-of-order handoffs and invalidates March caches without changing movement rules. No new RPC, replicated data field or per-frame scan.
- The guest driver also took AP decrement as permission to act during a physical roll. In one sample the guest received the manual prompt at 01:20:22.549 UTC and the roll did not start until 01:20:24.063. The first presentation guard still allowed requests in this gap. The final driver checks the matching fighter's manual prompt and the visible roll separately. It cannot award a result or reset the watchdog.
- Final automation after the correction, including ReplicatedFootprints, succeeded with 69 clean and 31 warning-bearing results in the default suite, 5 clean and 1 with warnings measured, 4 clean and 2 with warnings Champions. Zero failed or unrun. All 19 Blueprint checks passed again. Python 23 Tests + 34 Scripts passed including mismatched map rejection. Champions, Four Armies and weapon profile catalog checks all exited 0.

### Reversed ultrawide retest

The first retry `NetworkMatch-gzmm99hj` demonstrated the previously trapped IRN-01 walking from (47,22) to (46,24) to (44,25). The existing watchdog then caught a different problem at round 6 after 55.2 s idle. Roll 7F1E2F1548A469129D656A925AD0CB52 had already resolved faces 2 and 5 for one damage. The test driver kept responding to a retained attacker on a hidden roll control. PendingRollPrompt now limits the driver to a single prompt response per requested attack. This change only affects the development harness.

Final `NetworkMatch-0kd3eo0s`, 2560×1080 DX12 offscreen, reversed opening with 35 ms lag, 1% loss and 5 ms jitter, ran 3,193.7 s and passed with exit 0. Player 257 opened first. The IRN-01 used the outlet in round one. All three natural engagements and returns passed. The three paired surveys matched across all 44 profiles with the same CRC sequence as widescreen. Both peers ran VerifyMarch 1 and ApproachFilter 2. No MarchMismatch or ApproachMismatch. The two earlier reversed attempts also had matching initial static boards.

| Log observation | Widescreen | Reversed ultrawide |
|---|---:|---:|
| Host attack resolutions | 179 | 205 |
| Host RemainingHP=0 entries | 11 | 14 |
| Distinct paired dice IDs with identical ordered faces | 215 | 252 |
| All-purpose physical submissions / recoveries | 221 / 1 | 259 / 0 |
| Guest unconfirmed driver actions | 97 | 1 |

The two runs have different populations and dice. HP log lines are not a separate count of permanent campaign casualties. The final guest had one unconfirmed move at (18,23), chose an alternative and continued. No unconfirmed attacks remained. The 10-point army held one and committed nine. The wounded fighter returned to site 3 at 15/17, the defender withdrew one point to 6, site 3 ended at two and captured site 4 at seven. The launcher verified fighter continuity, three recovery records, army reconciliation and artifact custody from [3,13,32] to capture [3,257,32]. `FourArmies-jscct2tk` passed BattleSave, BattleRestore and AtlasRestart. Both restore tests were standalone replays of the recorded withdrawal state. Neither fixture contained a populated Legend. Multiplayer session resume and whole-match victory are outside this evidence.

## Camera, content and runtime limits

- Inspected both peers' Tactical-Inspection and Tactical-WithdrawalEdge captures in wideReview and revReview. Both show terrain, miniatures and highlights, with withdrawal controls at the edge. The widened guest opening fit both formations at 1600×900. No sky-only frame appeared in the inspected captures. This sampling cannot exclude a transient during streaming. The ultrawide guest neutral capture was dark. Ground tint differed across Forest views, and a damage tile can briefly overlap the initiative label. Two concurrent editor renders generated video-memory warnings on the 7,957 MB GPU. Preserve the local images for comparison.
- The automated PIE probes exercised standalone worlds. Manual Selected Viewport/new-window play, direct cursor selection behind occluders and restoration of every cutaway after changing fighters and leaving battle remain open. The Windows interaction helper could not start (OS error 3). The two rendered participants were editor-game processes on one computer. No separate machine was certified. Transient WorldMap missing initialization messages recovered during travel. Check the earliest camera frames and map readiness on slower machines.
- All base groups passed static connectivity. The live reconstructed crowd measured infantry. Other evidence includes cavalry in a control battle. A mixed cavalry/large-creature crowd on the revised shelf, dynamic prop removal under load, and a long autonomous production AI battle remain outstanding. The helper probe confirms a legal production AI move. The network driver has a separate policy.
- Two fresh standard Win64 Development cooks/stages succeeded. The final one used the production Game3 binary and all 13 configured maps plus the duplicate. Recook.log records BuildCookRun 1,122.48 s, exit 0, zero cook errors and nine warnings including Interchange mounts. FinalStagePath.txt locates the private stage. The staged game executable matched the built SHA-256 `0b9cec3138cd63b051332e2937c579dae162db480d5286dfe939d9f28bf40b26`. The later Editor7 change concerns only the editor match driver.
- Standard DX12 launch without gameplay flags reported EditorDefault=0, FourArmies=1, ArtOfWar=1, Champions=1 in both lobby (PID 19380) and direct Foundation map (PID 24180). Both entered play and exited 0. Both missed the 30 s close observation window, taking approximately 83.8 and 30.8 s from close request to observed exit, including startup activity. These are not isolated engine shutdown measurements. FinalStock.txt records the outcomes. The first stage also logged engine exit before the process disappeared. For reproduction launch the staged game with optional map URL, `-windowed -d3d12 -ResX=1600 -ResY=900 -ForceRes -nosound -unattended -UserDir=<fresh-dir> -abslog=<unique-log>`.
- **Stock populated combat is still unverified.** Direct map load establishes package availability only. Next, host and join using the standard lobby on two installs containing identical private maps. Start a measured Forest battle without pilot flags, check initial views before selecting anything, move cavalry and a large base through both restored approaches, switch behind each cliff, withdraw, return, and close after loading settles. Record host/client views, occupancy, exit timing and any missing content. Repeat the normal campaign and paired profile on the final occupancy build for an exact same-revision comparison.

## Repeatable commands

From the project root with UE 5.5.4 installed, start with the private content tree. Check for an existing derived map before running the authoring recipe. It intentionally refuses to overwrite one. Use a clean editor session for authoring. Verify the generated level and its dependencies on both machines before play.

```powershell
$ue = 'D:/UE5.5.4/Engine/Binaries'
$project = (Resolve-Path Skald.uproject).Path
$dotnet = "$ue/ThirdParty/DotNet/8.0.300/win-x64/dotnet.exe"
$ubt = "$ue/DotNET/UnrealBuildTool/UnrealBuildTool.dll"
& $dotnet $ubt SkaldEditor Win64 Development "-Project=$project" -WaitMutex
& $dotnet $ubt Skald Win64 Development "-Project=$project" -WaitMutex
$editor = "$ue/Win64/UnrealEditor-Cmd.exe"
& $editor $project -run=pythonscript "-script=$PWD/Scripts/prepare_forest_foundation.py" -unattended -NullRHI
& $editor $project -run=pythonscript "-script=$PWD/Scripts/verify_campaign_blueprints.py" -unattended -NullRHI
& $editor $project -unattended -nullrhi -nosound '-ExecCmds=Automation RunTests Skald' '-TestExit=Automation Test Queue Empty'
python -B -m unittest discover -s Tests -p 'test_*.py'
python -B -m unittest discover -s Scripts -p 'test_*.py'
python -B Scripts/generate_four_armies.py --check
python -B Scripts/generate_weapon_profiles.py --check
python -B Scripts/generate_champions.py --check
```

For the focused suites replace the filter with Skald.FourArmies and add `-SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar`, then add `-SkaldChampions -SkaldRequireOptimized`. Give each invocation an isolated `-UserDir` and `-ReportExportPath`. From a VS 2022 x64 developer shell compile each Tests/*.cpp separately with cl /std:c++17 /utf-8 /EHsc /O2 /W4 /WX and run each binary. Pass the individual U031/Live-174514/*.route files to TrialRoute.exe.

```powershell
$chain = @('--tabletop','--four-armies','--art-of-war','--champions','--natural-revolts','--tactical-artifacts','--warband-chain','--withdrawal','--forest-chain','--foundation','--timeout','4800')
python -B Scripts/test_network_match.py @chain --capture-tactical 1600x900
python -B Scripts/test_network_match.py @chain --capture-tactical 2560x1080 --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5
python -B Scripts/compare_battlefields.py HOST_SURVEY_DIR GUEST_SURVEY_DIR
python -B Scripts/check_four_armies_relaunch.py NetworkMatch-6mwztswm --art-of-war --champions --withdrawal-save --resolution 1600x900
```

Replace the report basename with a fresh successful local run. Use --resolution 2560x1080 for ultrawide. The launcher adds -SkaldMarchTerrain, executes skald.VerifyMarch 1 and skald.ApproachFilter 2 on both peers, and calls Skald.ValidateBattlefield on first initiative in each engagement. Pair the Group-0.csv parent directories from the corresponding host and guest logs. Reject missing guest frames, unexpected maps, stale results, and either mismatch marker. Local clocks are not a reliable battle key. Use the session, map and CRC.

For timing repeat the U03.1 Argoth probe with KIN-01 and IRN-01 on the revised board. Use distinct -SkaldMarchProbe prefixes, -SkaldMarchProfile -SkaldMarchAB on both, no terrain logging, skald.VerifyMarch 0, t.MaxFPS 60. Check each [MarchSample] Filter against the immediately preceding [TrialRoute] and use [MarchFrame] intervals in the sample window. Do not run cook or compile alongside this measurement.

For a standard cook, set $out to a new absolute private directory with sufficient space. No changes to shared packaging defaults are required.

```powershell
$maps = (@(Get-Content Config/DefaultGame.ini | Where-Object { $_ -match '^\+MapsToCook=' } | ForEach-Object { $_.Split('"')[1] }) + '/Game/Blueprints/Maps/ForestMaps/Skald_BM_Forest_Camp_01_Foundation') -join '+'
& $dotnet "$ue/DotNET/AutomationTool/AutomationTool.dll" BuildCookRun "-project=$project" -target=Skald -platform=Win64 -clientconfig=Development -skipbuild -cook -stage -pak "-map=$maps" "-CookOutputDir=$out/Cooked/Windows" "-stagingdirectory=$out/Staged" -nop4 -unattended -utf8output
```
