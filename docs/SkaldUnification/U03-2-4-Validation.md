# U03.2.4 — Battlefield performance and campaign certification

Local investigation, December 29–30, 2026. Recovery branch `codex/skald-u0323-runtime-stability-local` remains at `567435c50907246ba77366ec62e559bb9ea75897`. Working branch `codex/skald-u0324-battlefield-performance-local`. Use `Saved/Diagnostics/U0324` for the private evidence below. Do not stage diagnostics, private content or user settings. Both peers must use matching builds, including the revised reliable tactical command RPC.

## Reproduction and controls

* Use the source engine's bundled dotnet 8.0.300 and UnrealBuildTool.dll with `SkaldEditor Win64 Development` then `Skald Win64 Development`, absolute project path and `-WaitMutex`. Initial builds succeeded including UHT, 124.60 and 129.41 seconds. XGE reported a license warning.
* `FinalDefault` ran Automation RunTests Skald. 70 clean, 32 warning successes. `FinalMeasured` and `FinalChampions` ran the overlapping Skald.FourArmies group with Four Armies, optimized meshes and Art of War, adding Champions and strict mesh checks in the latter. 6+1 and 5+2 respectively. Zero failed, skipped or in progress. `FinalBP` compiled 19 in memory, zero warnings or errors. No Blueprint resave.
* MSVC 14.38 /std:c++17 /O2 /W4 /WX, 31/31 portable programs. TrialRoute reproduced five Desert and three DesertNav recordings from U0323. Catalog --check succeeded for generate_four_armies, generate_weapon_profiles and generate_champions. The cook list resolved 20 maps.
* No changes to the substep settings, dice launch or interpretation, combat rules, AI budgets, connection timeouts, watchdogs, elevation policy, renderer defaults, maps or assets.

## GPU and loading investigation

U03.2.3 sampled 7,790/7,834 MiB for the entire device on normal/reversed runs. Earlier U03.2.2 device-hung breadcrumbs involved RenderVelocities and CaptureConvolveSkyEnvMap. The earlier crash budget snapshot was 3,182 of 4,079 MiB with no DRED page fault. Neither proximity to 8 GiB across processes nor these last passes prove the cause.

The matched stock lobby benchmark uses the staged inner Skald.exe, a new UserDir, DX12 windowed at each requested resolution, ForceRes, nosound, unattended, seconds=60, csvGpuStats and ExecCmds `t.MaxFPS 60,csvprofile frames=600,MemReport -full,rhi.DumpMemory,r.DumpRenderTargetPoolMemory`. The initial U03.2.3 attempt with -csvCaptureFrames instead asserted before RHI initialization in RenderUtils.cpp:1632. Inspect BeforeWide/Saved/Crashes. This is a profiler startup failure. Both BaseWide and BaseUltra completed with capture deferred to ExecCmds.

In BaseWide the reported 2,048 MiB Nanite cluster buffer is a reserved address range with r.Nanite.Streaming.ReservedResources=1. See UE 5.5.4 NaniteStreamingManager.cpp around 1260. It cannot be added to physical residency. MemReport lists 512 MiB virtual shadow physical pages, 85.38 MiB HZB pages, a 72.25 MiB Lumen final radiance atlas, several 64 MiB Lumen lighting targets and a 48 MiB menu texture. Static mesh memory stat was 8.11 MiB at lobby startup. No pool cuts or graphics reductions.

With `--runtime-profile`, Development peers record actual frame intervals, UE game/render/GPU counters, sampled DXGI adapter-local process usage and budget, UE render asset pool and reported overage. Windows contain about two seconds or end on a stage change. Stage names describe local state, not an authoritative travel log. Correlate with CampaignReturn and NetworkMatch, including results and restoration. Hardware timings can lag a frame. Blank or zero timers are excluded. An abrupt driver stop can lose the last partial window. The script `python -B Scripts/battlefield_profile.py Saved/Diagnostics/NetworkMatch-...` summarizes each peer. Short detailed CSV captures on first combat per territory add overhead. No sampling is enabled by default.

CompactBattleHUD previously decoded the 1536×1024 Lion/Iron and two 1254×1254 square atlases at construction. It now reserves the same layout when art exists and imports only the sheet requested. This defers up to 18 MiB of BGRA8 pixels per HUD before the first inspection, excluding allocator overhead. First use still has a synchronous decode. This allocation calculation is distinct from device-wide savings.

### Cold preparation

Private cache commandlet, -run=DerivedDataCache -fill -TargetPlatform=WindowsEditor -ddc=NoZenLocalFallback -LocalDataCachePath=<fresh private path> -NullRHI. Cold/Run.log shows the writable override, 7,589.35 s elapsed, 29,905 compiled shaders, zero errors and nine Interchange mount warnings. Dwarf_MountedSpearnSh_0926074142 took 139.94 s, Dwarf_MountedAxenShie_09260 137.19 s, LizardFolk_Ziller 114.76 s. This independently establishes that preparation costs can exceed a peer's connection window. It does not identify the exact thread stall in the historical 169 s run. The cache fill follows many soft dependencies and is substantially broader than a join.

The initial short-name fill matched both Blueprint and GothicTemple OverviewMap. The optional editor launcher `--prepare-ddc <private folder>` resolves explicit lobby, root and overview paths, waits for the commandlet before opening a socket and checks writable cache, map processing and successful completion. Both peers receive that same private cache. Do not point this argument at a shared cache. This is offline preparation with console feedback, not a production timeout change or a new loading screen.

### Action integrity

NetworkMatch-070ytja4 lacked a server receipt identity. The guest observed one AP unchanged for three seconds at 20:26:48 UTC. The host resolved a preceding hit at 20:26:44 and ended the activation at 20:26:48. That evidence cannot distinguish presentation overlap, invalid targeting and a stale harness observation. Actor suffixes differ by peer. Do not call it a lost packet.

Native click and harness requests now carry a controller sequence, replicated Champions activation stamp and expected action count. The server checks identity, current activation, budget, pending combat, presentation, opposing side and roster membership, then invokes the existing PerformAttack validator. An acceptance means an action was spent, not that the hit landed. Reliable owner receipts refresh controls. Presentation drain allows a fresh evaluation, never an automatic gameplay replay. The driver discards stale activation observations and retains the three-second diagnostic deadline. For traces compare Send, Authority, Ack, the ordinary queued resolution and the separate roll/final health evidence. Client and server sequences are controller-local. No post-hoc reconstruction of a missing U03.2.3 request is possible.

### Terrain controls

The retained Ruins B survey 6DE26C5D45E78A13C35146AC907BDA7E places the five stair anchors (15,16), (16,16), (17,16), (16,17), (17,17) in group 0 region 5 at approximately 290,245,201,216,201 cm. These have internal links, not five separate islands. The west/east approaches (14,16) and (18,16) fail full-base clearance. Groups 1–4,6,9 have only the central two stair stands. A geometry change needs a duplicate with continuous base clearance at both ends and a new 44-profile survey. No coordinate exceptions.

## Physics cost and reliability

Run Skald.Dice.PhysicalCadence with the U03.2.3 command, -SkaldDiceFairness, and -SkaldDiceSamples=16 (Matched), then 16 with a process-only engine ini override for bSubstepping=False (Control), 256 (Stress), and 256 with -SkaldIndependentSeed=241230 (Independent). Separate UserDir, abslog and ReportExportPath per run. Parse each with Scripts/dice_cadence_report.py. Skip AutomationController echoes. Check index.json even if the editor exits zero.

| Hz | Off physical /16 | On physical /16 | Off median / p95 µs | On median / p95 µs |
|---|---:|---:|---:|---:|
|60|16|16|165.5 / 319.7|161.6 / 285.7|
|30|16|16|160.9 / 360.2|204.6 / 415.9|
|24|7|16|166.6 / 339.9|233.7 / 402.9|
|20|1|16|158.6 / 331.4|232.1 / 431.4|
|15|0|16|175.4 / 396.5|294.7 / 595.8|
|10|0|16|169.5 / 433.0|322.2 / 641.6|

Timed the first half-second of World Tick wall time per throw in NullRHI, including synchronization. This excludes long failure tails. The 15 Hz case uses seven ticks. The off-control fixture **failed as expected**, 56 recoveries and 116 retries. Matched passed with three retries. Its seeds are a subset of Stress. Stress repeated U03.2.3 exactly on the counts, 1,536/1,536 physical, 13 retries, seven invalid faces and six unsettled decisions. Independent used a separate stream of 1,536 distinct launch seeds with 1,536/1,536 physical, 19 retries, nine invalid faces and ten unsettled. No tuning. Independent single-die observations only, n=384, counts 63/67/70/60/62/62, Pearson chi-square 1.09375, five degrees of freedom. No strong deviation in this sample. Multi-die throws can share collision history. This screen cannot establish fairness.

The timing contrast isolates the dice-world cost and is not a project-wide causal estimate. Retain the successful U03.2.3 settings. Never deploy the negative control. Unreal suite warning successes are counted as executed passes. The separate control's intentional failure is excluded from those totals.

## Paired rendered campaign evidence

Use the U03.2.2 private maps and run from the repository root, without concurrent cooking or additional UE clients.

    python -B Scripts/test_network_match.py --tabletop --four-armies --art-of-war --champions --natural-revolts --tactical-artifacts --warband-chain --withdrawal --multi-refuge --forest-chain --foundation --dice-fairness --runtime-profile --timeout 4800 --capture-tactical 1600x900 --arena-neutral

Repeat with 2560x1080 replacing the resolution and append `--reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5`. Both used the existing offscreen DX12 capture workaround for ambient cubemap, 60 FPS cap and default scalability. The development driver selects a suitable prior-conquest fixture and prefers a legal enemy site with multiple exits. It waits for attacker readiness after selecting a defender destination and verifies the original selection and the actual returned destination. Failure to exercise at least two options fails --multi-refuge. No fabricated combat results.

| Evidence | Normal | Reversed choices |
|---|---:|---:|
| NetworkMatch | jeg7ps9r | 9f6nu28o |
| Duration s | 2355.79 | 2359.55 |
| First player ID | 257 | 257 |
| Host/guest basic attack commands | 69 / 104 | 77 / 110 |
| Accepted / resolved | 172 / 172 | 187 / 187 |
| Rejected during presentation | 1 | 0 |
| Missing / extra owner receipts | 0 / 0 | 0 / 0 |
| Physical dice submissions | 208 / 208 | 216 / 216 |
| Ruins / Arena / Foundation / outside | 117 / 51 / 36 / 4 | 126 / 47 / 39 / 4 |
| Unsettled retries / RNG | 1 / 0 | 3 / 0 |
| Identical unique network rolls | 200 / 200 | 209 / 209 |
| Arena estimated median FPS during rolls | 28.6 | 29.1 |
| Defender routes / chosen site | 3 / 7 | 4 / 8 |
| Post-withdrawal relaunch | FourArmies-kq44j2bp | FourArmies-j9y5aeog |

Reversed opening decisions do not guarantee a different initiative winner. Both traces passed the opening verifier, and both had player 257 first. Both completed 5 vs 10 capital uprising, 12 vs 3 populated neutral conquest and 11 vs 3 field engagement. All three survey pairs per run matched across 44 profiles on 2304, 1920 and 2304 cells with CRCs d865bfb5, 903f6aab, abcba521. Zero logged movement mismatches, unconfirmed commands, ensures or Unreal errors. Runner stopped editor peers with exit 1 after success. No claim of graceful shutdown from those exit codes.

The normal guest request 85 at 06:55:01.102 UTC, stamp 3386E4804995EE888C4CC6AB66FA0F35, slot 12 targeting slot 14, hit the server presentation gate at .119, with AP still 1. Ack Presenting at .146, Ready at .432. After a new legal evaluation, request 86 spent exactly one action, ack 06:55:03.693 AP=0. The new trace confirms a recoverable presentation race and does not prove causation in the old trace. No automatic resubmission on the server. Aggregate counts agree. Roll agreement is checked independently from action receipts.

Final attack 4 → 3 and 3 → 7 respectively. Held one, sent eleven, evacuated one at 17/17 or 16/17, ten occupied, zero attacking casualties in these final engagements. Defenders evacuated one each to 7 and 8. Matching carrier evidence [4,13,32] and [3,13,32], captures [4,257,32] and [3,257,32], three and four recovery records. Repeat `python -B Scripts/check_four_armies_relaunch.py NetworkMatch-<id> --art-of-war --champions --withdrawal-save --archive-probe --resolution <resolution>`. Both passed BattleSave, BattleRestore, AtlasRestart including populated archive checks. These use isolated standalone saves, not multiplayer resumption.

### Performance and residency

Whole-device 10-second nvidia-smi samples, MiB median / p95 / peak. U03.2.3 normal 7608 / 7783 / 7790 vs 7693 / 7696 / 7733 (235 samples), reversed 7687 / 7823 / 7834 vs 7631 / 7755 / 7780 (236). U03.2.3 Arena roll FPS 18.75 / 28.25. Different launches, layouts, starting seats, profiling overhead and board populations prevent attributing these changes solely to code. U03.2.3 did not capture equivalent per-process frame series.

| Run and stage | Host interval median / p95 ms | Guest interval median / p95 ms | Host game / render / GPU median ms | Guest game / render / GPU median ms | Sampled peak host / guest MiB | Above budget samples host / guest |
|---|---|---|---|---|---|---|
| Normal strategic site 0 |16.66 / 20.88|16.66 / 19.64|2.56 / 4.61 / 5.64|2.56 / 4.66 / 5.45|4149 / 3653|2 of 29 / 0 of 22|
| Normal Ruins |25.48 / 32.33|25.59 / 32.29|4.41 / 25.14 / 10.60|3.99 / 25.29 / 10.77|3510 / 3639|0 of 582 / 0 of 579|
| Normal Arena |35.22 / 45.17|49.67 / 61.47|10.04 / 33.61 / 13.46|10.43 / 47.22 / 18.67|4009 / 4461|273 of 274 / 275 of 275|
| Normal Forest |17.65 / 25.58|20.43 / 32.95|4.38 / 17.41 / 7.24|4.28 / 20.33 / 8.18|3653 / 3981|1 of 230 / 230 of 230|
| Reversed strategic site 0 |16.67 / 24.94|16.69 / 25.26|2.85 / 5.28 / 5.69|2.37 / 5.19 / 5.75|4178 / 4037|2 of 28 / 1 of 23|
| Reversed Ruins |29.66 / 36.05|26.75 / 33.59|4.41 / 29.29 / 12.70|3.79 / 26.46 / 11.41|3615 / 3679|0 of 609 / 0 of 609|
| Reversed Arena |35.25 / 56.00|44.71 / 58.29|10.21 / 33.78 / 14.45|9.83 / 42.69 / 17.70|4015 / 4445|257 of 259 / 259 of 259|
| Reversed Forest |53.07 / 74.63|52.93 / 74.76|4.30 / 52.93 / 24.63|3.96 / 52.82 / 23.41|3638 / 4217|0 of 245 / 245 of 247|

The 1,000 MiB streaming pool reported peaks of 56.99 and 57.90 MiB over on Arena guests, zero on both hosts in combat. Median process budgets were about 3,660 MiB in Arena. The first strategic samples after Arena were 3716/4297 and 3891/4192 MiB, after Forest 3296/4001 and 3779/4706. The run stops shortly after reconciliation. No long idle plateau or proof of a leak. Guest strategic intervals peaked at 7.30 and 5.27 seconds. Normal first travel peaked at 3.78 s on each peer. Brief results and loading windows are not steady-state benchmarks.

Short 240-frame GPU captures show median Arena host shadow depths 2.93/2.87 ms, Lumen screen probe gather 2.18/2.57 ms, post 0.21/0.25 ms. Reversed Forest shadow depths 10.23/8.52 ms host/guest, used render-target pool about 1869/1905 MiB vs 926/926 in Ruins. Physics in the six host captures measured 0.031–0.046 ms game thread and 0.115–0.318 ms aggregate workers at median. These counters overlap and cannot be added to infer total frame time. DX12 budget overruns are real, but neither run reproduced a device hang.

Visual review of both peers showed matching initiative values 2/6 and 3/1, legible dice and labels, visible bases and health markers, conspicuous VRAM warnings, and dark Arena silhouettes. The normal withdrawal edge showed both troop groups and distinct instructions. Reversed results showed opposite outcomes. These captures precede the separate Arena grade study. No expanded ability sheet was requested in those logs.

## Additional reproducibility checks

* Replayed the receipt analyzer against both complete logs. For each controller sequence, join the original actor slot, target slot and activation GUID to the server decision. Compare that decision's status and post-command AP to the owner's matching receipt. All 69 + 104 and 77 + 110 were unambiguous, with zero mismatches. The later Ready message does not count as a second decision. A dedicated negative test alters each field independently.
* The diagnostic test in Desert II uses the existing editor fixture on /Game/Blueprints/Maps/DesertMaps/DesertMap_02. Use the four pilot flags, -SkaldMarchTerrain -SkaldCrowdProbe and ExecCmds `skald.VerifyMarch 1,skald.ApproachFilter 2,Skald.ValidateBattlefield,Skald.ProbeCrowd,Quit`. The 16-unit snapshot reproduced two contacts, eleven approaches and three waits. AI started one activation for each side. Repeat separately with -SkaldCrowdSolo=2, 8 or 10. Removing seven allies while keeping the subject and **all eight enemies at identical anchors** changed KIN-09 (13,25) from 0 to 21 accessible destinations and a legal step toward (13,21), IRN-01 (35,19) from 0 to 7 toward (35,21), IRN-09 (35,25) from two non-improving stops to eight toward (35,27). No MarchMismatch or ApproachMismatch across DesertFull, Desert2, Desert8 or Desert10. Occupancy explains this snapshot. It does not establish how many rounds congestion can last. Do not change the terrain or grant extra passage.
* Python discovery using `python -B -m unittest discover -s Scripts` and `-s Tests` passed 43 and 36 tests, including synthetic missing/mismatched receipts and preflight refusal. See Scripts-verified.txt and Tests-verified.txt.
* Initial post-camera checks in ReviewedDefault, ReviewedMeasured, ReviewedChampions passed 103, 8 and 8 respectively. ReviewedBP checked 19. Initial Arena screenshots changed by only 0.3 luma, but the study did not verify that gameplay possession retained its camera. Exclude the initial Arena and Study folders from any treatment claim. The final fixture rebinds after startup, rejects the wrong view target and records the lens location and grade before capture.

## Loading and menu regression

Run `python -B Scripts/test_network_match.py --prepare-ddc Saved/Diagnostics/U0324/PrivateCache --tabletop --four-armies --art-of-war --champions --placement-only --menu-flow`. This invokes actual widget delegates on loopback in editor game mode with NullRHI. It is not an OS-input or packaged test. The network deadline starts after preparation.

* NetworkMatch-um87dk7s, partially populated cache, 1,122.035 s before connecting, 4,238 shader jobs at final summary, zero errors, nine warnings. A clustered-shading job took 118.89 s. The host configured four seats, including two AI, then returned to two human seats. The guest submitted Join and the host accepted it 1.054 s later. **Failed LobbyReady**. No guest LobbyJoined or faction selection. This was a post-join failure.
* Review found that ULobbySessionWidget could miss late local identity when slots replicated before player state. Its last fallback depended on Slate paint ticks. The new world timer checks only while the initial binding is unresolved, refreshes from actual replicated state, clears on success and on teardown, and never sets readiness or chooses a faction. The driver logs seat and enabled controls. No changes to host permissions, detours around controls or extra timeout.
* NetworkMatch-gzmuz6s9 repeated the command on the same cache, both peers confirmed the private path. Preflight 89.129 s. Guest submitted Join at 17:29:41.974 UTC, host accepted at 17:29:43.029. Local slot 1 bound via the new path at 17:29:43.106, 79 ms after guest map load. Name and combo enabled at .224. Lobby, identities, territory IDs and placement passed with 28 batches and 258 first. The timer actually ran. This isolates a late binding defect, without attributing every historic timeout to it.
* The cache evolved across tests and the first cold map set was broader. Do not interpret these figures as an optimizer speedup. The optional commandlet can be very slow, particularly on machines preparing SM5 permutations. Keep it outside the join window. A genuinely cold two-machine join under full rendering and real driver shader caches remains open.

* NetworkMatch-dx_e8vfl repeated the widget run using the ordinary editor test cache and `--reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5`. Late guest seat binding at 17:36:53.983, 94 ms after lobby load. Host and guest finished placement with 28 batches and player 257 first. Both menu passes use the lobby correction. The earlier six complete battles predate this late-seat change and the Arena-only camera adjustment.

### Populated Arena timing control

Four sequential offscreen 1600×900 probes at a 24 FPS cap, 480 frames each. Same 16 models, four in contact and twelve with routes, no waiting fighter, production AI started on both sides. The order was on, off, off, on. Each off case used only the process override documented above. Use the Arena study flags plus -csvGpuStats and ExecCmds `t.MaxFPS 24,Skald.ProbeCrowd,csvprofile frames=480`. This measures a populated scene rather than live dice during every frame. There was no concurrent cook or build.

| Capture | Game-thread physics median/p95 ms | Aggregate worker physics median/p95 ms | Whole game thread median/p95 ms | Frame median/p95 ms |
|---|---|---|---|---|
|PhysicsOn1|0.0352 / 0.0492|0.2262 / 0.2722|4.064 / 5.285|41.652 / 42.398|
|PhysicsOff1|0.0316 / 0.0416|0.1389 / 0.1729|3.865 / 4.683|41.657 / 42.389|
|PhysicsOff2|0.0328 / 0.0751|0.1445 / 0.1796|3.994 / 6.021|41.671 / 43.380|
|PhysicsOn2|0.0347 / 0.0447|0.2259 / 0.2701|3.977 / 4.715|41.658 / 42.360|

The median cost increase in this scene is approximately 0.08–0.09 ms of worker CPU. The FPS cap masks throughput differences. The first RT pipeline link took 11.57 s during setup, compared with milliseconds on subsequent launches. This is evidence of cold DX12 preparation cost, not a device removal. These early captures first revealed streaming changes in the six-second image. Use the later three-image sequence for grading decisions.

## Final build, automation and Arena review

* The seat build ran internal UHT with warnings-as-errors for SkaldEditor and Skald, both successful. The last change affected only the standalone camera study schedule. Both targets rebuilt in 44.66 and 52.56 s (abacheck logs). The XGE license warning persisted for the editor. Game linked via local UBA.
* ShipCheckDefault 103/103 (71 clean, 32 warning successes), ShipCheckMeasured 8/8 (7 + 1), ShipCheckChampions 8/8 (6 + 2). Zero failed, not run or in progress. ArenaShadows ran in all three. These are overlapping tests. ShipCheckBP checked 19 in memory without errors or saving packages. One transient local Zen HTTP warning cleared on auto-launch in 12.855 s. The original 17 protected map hashes still match the U0322 manifest.
* The fixed Arena test uses `/Game/Arena/Maps/Demonstration_Battlefields -game -d3d12 -RenderOffscreen -ForceRes -ResX=1600 -ResY=900 -SkaldMarchTerrain -SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions -SkaldCrowdProbe -SkaldArenaStudy=<fresh directory> -ExecCmds="t.MaxFPS 60,Skald.ProbeCrowd" -seconds=55` with separate UserDir and abslog. Repeat at 2560×1080. The fixture contains 16 models. It does not alter the map. Rebind at two seconds after startup auto possession. Require the correct view target at each screenshot. Logged camera (-899.992,-632.610,757.380) remained identical. Sample original, treatment and restored settings at 14, 23 and 33 s. Eight-bit image luma uses Pillow convert("L"), full image, threshold below 32.

| View | Mean before / after / restored | Very dark pixels before / after / restored |
|---|---|---|
|Fixed1600x900|33.65 / 52.40 / 34.66|37.27% / 5.32% / 34.24%|
|Fixed2560x1080|35.87 / 54.79 / 36.82|31.14% / 3.11% / 28.49%|

Review of all six images shows improved legibility of the figures and bases against wooden platforms. Some silhouettes still blend into deep shadow. There is a small time-dependent difference between controls. The treatment changes camera shadow gamma from 1.32 to 1.55 and midtone gain from 1 to 1.45, retaining camera overrides. No global exposure, texture, post-process scalability or world light changes. This verifies the view treatment on a directly loaded board. It does not certify the streamed multiplayer view after the final camera change or manual orbit, zoom and cutaway input.

### Transitional frame costs

All four rendered peer exports matched every recorded frame to a sampling window. Columns give the longest observed interval in each stage over the three boards. The brief phases have unequal numbers of frames. A frame crossing a state boundary is classified by its end state.

| Peer | Prepare ms | Travel ms | Deployment ms | Return to strategic ms | Maximum local travel MiB |
|---|---:|---:|---:|---:|---:|
|Normal host|227.2|3776.2|3788.5|523.2|4157|
|Normal guest|232.6|3777.3|4729.7|368.2|4545|
|Reverse host|425.5|1312.3|1363.8|136.9|4155|
|Reverse guest|419.6|1115.1|603.1|1329.9|4301|

Initial overworld entry is excluded from the return column. The guest's long normal deployment and residual Arena pressure warrant separate load-time and residency traces on two GPUs. No individual resource lifetime or Nanite GPU time was established from the memory report alone.

## Isolated Win64 Development package

BuildCookRun (bundled AutomationTool, project Skald, Win64 Development, -skipbuild -cook -stage -pak -nop4 -unattended, map argument from `python -B Scripts/battlefield_audit.py --cook-list`, separate CookOutputDir and stagingdirectory). Full cook 3,955 packages, zero errors, nine pre-existing /Interchange/Pipelines mount warnings. UAT and UnrealPak returned 0. The IoStore export listing contained all 20 requested maps plus BattleMap, 21 distinct nonempty hashes. This checks inclusion, not remote file equality.

Local Windows directory `M:\Skald-U0324-Fresh-20261230-125259\Staged\Windows`. Inner Skald.exe SHA-256 `34a8dbf1216613bd2f8446dc075cd8e8cf2dfce7baae6878cd3809e7c5513035` matches Binaries/Win64. Both isolated launches loaded Skald_Lobby with FourArmies, ArtOfWar and Champions equal to 1 without gameplay flags. Each ran for 60 seconds using the diagnostic capture described above, without a concurrent cook. Startup is process creation to LoadMap completion. Shutdown is exit request to process termination. Frame data are 600-frame CSV median/p95 ms.

| Stock build | PID / exit | Startup / shutdown s | Frame | Game | Render | GPU | Used RT MiB |
|---|---|---|---|---|---|---|---:|
|U03.2.3 wide|16444 / 0|3.747 / 13.772|16.667 / 16.792|1.063 / 1.215|3.194 / 3.518|5.353 / 8.995|1446.86|
|U03.2.4 wide|11380 / 0|11.186 / 8.339|16.669 / 16.871|1.081 / 1.310|3.455 / 4.221|5.119 / 9.886|1446.86|
|U03.2.3 ultra|20976 / 0|2.848 / 8.552|16.666 / 16.757|1.073 / 1.207|3.205 / 3.534|5.583 / 9.742|1469.54|
|U03.2.4 ultra|19404 / 0|3.354 / 8.178|16.665 / 16.790|1.074 / 1.230|3.214 / 3.507|5.385 / 9.063|1469.54|

Wide and ultra peaked at 2308.39 and 2344.23 MiB DXGI usage on a 7189 MiB budget, with no pool overage. The first launch gap between SM6 support check and adapter discovery was 4.686 s versus 0.736 s on the second. Actual lobby loads took 0.119 and 0.115 s. The 7.755 and 7.658 s after log close account for most shutdown time. A single pair cannot establish a performance trend. This verifies bounded process exit, not an interactive menu quit. No DX12 device hang reproduced.

**Certification remains partial.** The stock binary excludes NetworkMatchDriver. No stock peer joined another PC. No claim for stock lobby interaction, tactical gameplay, saved match, menu restart or manual camera checks. The automated campaigns, widget runs, camera study and relaunch checks are separate evidence. Next prioritize a matching two-machine stock capture with DRED and per-adapter budgeting. Measure the post-Arena idle plateau and identify retained allocations before changing pool sizes or production asset lifetimes. Keep the reviewed Ruins board until a separate geometry study supports a replacement.

## Remaining certification on the installed build

The Windows desktop helper could not start (OS error 3, repeated after reset). Offscreen captures and widget calls do not certify physical mouse, keyboard, LAN or stock two-machine behavior.

1. Copy the entire same staged Windows directory privately to two DX12 PCs. Compare SHA-256 for Skald/Binaries/Win64/Skald.exe and every file under Skald/Content/Paks. Keep the private maps local. Choose new empty UserDir paths on both machines. Launch Windows/Skald.exe with `-windowed -ResX=1600 -ResY=900 -UserDir=<disposable absolute directory> -log`, no gameplay switches, direct travel or driver.
2. Use Multiplayer → Host, then Multiplayer → enter host IPv4 and port → Join. Assign distinct factions and ready both players. Record startup, join, deployment and first usable frame from each side. Verify initiative, alternate movement and attacks, dice, damage and retained controls. Orbit and zoom behind foreground objects, select and deselect both sides and target through restored cutaways. Inspect a shaded Arena figure and open each ability sheet twice to check cold icon load and reuse.
3. Play consecutive battles. Select a retreat site with multiple destinations before the attacker readies. Confirm the stored destination, casualties, survivors, artifacts and HUD after the opponent readies and both return. Repeat at 2560×1080 with seats exchanged. Check GPU budget, streaming warnings and any device-removed diagnostics separately on each machine.
4. Return to the main menu and start again without restarting the process. In **standalone**, create a disposable post-battle save, quit, reload with the same private UserDir, compare identities, assignments, recovered HP and turn state, then quit from the menu. Record process IDs, exit codes and request-to-exit durations. Do not use an existing player slot or infer online resume from standalone.
