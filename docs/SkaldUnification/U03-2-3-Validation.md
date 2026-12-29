# U03.2.3 | Battlefield runtime stability

**Final result — physical stability and both campaign regressions passed. Follow-up required for graphics, cold-start and crowd coverage.** See the final evidence below. The earlier failed withdrawal run remains part of the record.

## Published diagnostic starting point

Reconstructed from f2a59f70. This is an instrumentation checkpoint. No changes to RNG, face selection, retries, timing, or network outcomes. No binary assets.

## Reproduce

Build Development with the same local U03.2.2 maps. Repeat the normal Arena engagement with the original settings and capture one fresh host log per run. Keep LogSkaldDice at Log or more verbose. Run from the repository root.

    python -m unittest discover -s Tests -p test_dice_recovery_audit.py
    python Scripts/dice_recovery_audit.py Host.log

Look up recovery_ids in the host log. Each non-shipping [DiceDecision] records one unresolved die just before a retry or fallback. Attempt starts at 1. Index starts at 0. Timeout is independent of Reason. Local is arena-relative, Rotation is world space, Speed is cm/s and SpinDeg is degrees/s. FrameMs is world delta at the decision, not GPU or Chaos execution time. Missing bodies have sentinel velocities. Missing poses use zero position. Match timestamps to a physics trace before attributing a cause.

Counts are per manager GUID. Other or unknown includes numeric starts and partial evidence. A truncated log cannot prove completion. Compare peer network IDs and values independently. Legacy logs have no per-die reasons.

## Checks and remaining work

Compiled SkaldDiceManager.cpp alone with MSVC 14.38 and UE 5.5.4 Game Development response settings without PCH. Four analyzer tests passed. U0321 wideReview host log yielded 222 submissions, 221 physical and one recovery with two timeout retries on that roll.

Pending full editor/game builds, matched Arena reproduction of the 29 historical recoveries, reversed multiplayer regression and packaged validation. No claim of a runtime fix. Keep elevation disabled and retain the U03.2.2 validation checklist.

## Local integration and controlled reproduction

29 December 2026. Local branch `codex/skald-u0323-runtime-stability-local` starts at diagnostic commit `8b3ae33d518b588d4ac7c99665c9e3d2e4f58bc1`, sole parent `f2a59f700b25d043f0c5c7c0fcb7f9dec21c6065`. The section above records the incoming state. Local evidence is under `Saved/Diagnostics/U0323` unless otherwise noted. No changes to maps, elevation, saves, engine source, combat rules or network timeouts.

### Physical outcomes

Host manager GUIDs and replicated network IDs have different scopes. Count one result per manager GUID, then compare ordered (network ID, faces) pairs independently. Retry counts describe relaunch events, while DiceDecision describes individual unresolved bodies. The analyzer now skips copies of warnings echoed by AutomationController, and the manager only logs Retry for bodies actually relaunched.

U03.2.2 normal `NetworkMatch-dnn8idlu` had 208 fully physical submissions of 237 with 63 timeout relaunches. Ruins B was 148/148 and Foundation 36/36. All 29 recoveries were in the 49 Arena submissions. Approximate frame rates from host log frame deltas over roll durations were 22.5–24.0 FPS for these recoveries (median 23.5). Earlier full-quality `NetworkMatch-picc1476` also had two Arena recoveries. Reversed `NetworkMatch-4hi3up8m` finished 243/243 physically. These observations alone do not establish causality.

`Skald.Dice.PhysicalCadence` runs the production D6, arena, manager, collision and face sampling in an isolated authority world without any battlefield scenery. It varies only launch seeds and world tick duration, including single dice, simultaneous initiative, paired and six-die throws. It checks completion, callback count, D6 bounds, pose count and the actual upper face. Controlled seeds govern launches, never the desired result. Disabling substeps for the control reproduces the failure without a GPU or network.

| World Hz | Substeps off, first 16 | Substeps on, same 16 | On, 64 including first 16 |
|---|---:|---:|---:|
| 60 | 16 | 16 | 64 |
| 30 | 16 | 16 | 64 |
| 24 | 7 | 16 | 64 |
| 20 | 1 | 16 | 64 |
| 15 | 0 | 16 | 64 |
| 10 | 0 | 16 | 64 |

* `NoStep24/Run.log` and automation JSON record the **expected control failure** (40/96 physical, 56 recoveries, 115 timeout retries and one invalid face retry). Process exit 0 alone would misclassify this. All 140 unresolved fallback bodies were unsettled. Single dice failed 11/24, pairs 29/48 and sixes 16/24. Die-to-die collisions are not required. For example, GUID `7CD622F24297B10FFED25193A6301A06` attempt 3 at 41.67 ms, age 5.000 s, remained awake at local (-83.329, 89.796, -197.647), 38.31 cm/s and 87.715 degrees/s near the floor. This is ongoing motion within the arena. The valid face test never received a settled body.
* `Stress/Run.log` and automation JSON record **384/384 physical**, zero recoveries, three invalid-face retries and one unsettled timeout retry. Counting the matching 96 again would double count observations. This is a settling regression, not an independent statistical fairness sample.
* UE 5.5.4 `PhysicsSettings.cpp` and `PhysicsCore/Private/ChaosScene.cpp` use a single capped synchronous step without substepping. Coarse integration and lost simulation time on slow frames make small contacts unreliable against a game-time deadline. Enabling synchronous substeps in `Config/DefaultEngine.ini` limits steps to about 16.67 ms, up to six per frame. This affects **all synchronous physics** and can add CPU work. Long hitches beyond roughly 100 ms can still lose simulation time. No changes to arena geometry, CCD, spawn lanes, impulses, sleep criteria, alignment, retry limit, emergency recovery or authority. The control isolates the step policy, not a specific internal Chaos solver fault.

To repeat, run UnrealEditor-Cmd with the project, `-unattended -NullRHI -NoSound -SkaldDiceFairness -SkaldDiceSamples=64 "-ExecCmds=Automation RunTests Skald.Dice.PhysicalCadence" "-TestExit=Automation Test Queue Empty"` and fresh absolute `-UserDir=`, `-abslog=`, `-ReportExportPath=` paths. For the negative control use 16 and add `"-ini:Engine:[/Script/Engine.PhysicsSettings]:bSubstepping=False"`. Inspect the test JSON and run the recovery analyzer on each raw log.

### Build and regression

UE 5.5.4 bundled dotnet 8.0.300 + UnrealBuildTool, project, Win64 Development, -WaitMutex. SkaldEditor and Skald both exited 0 (`*-fixed.txt`, 30.94 and 118.96 seconds). XGE printed a license warning. No reflected header edits. Default automation 70 clean + 32 warning successes, Measured Four Armies 6 + 1 and Champions Four Armies 5 + 2. Zero failed or not run in each JSON. Pilot subsets overlap the 102 default tests. `FinalBP/Run.log` checked 19 Blueprints in memory without saving, commandlet 0 errors and 3 warnings. MSVC 14.38 C++17 /W4 /WX passed all 31 portable executables. Python discovery passed 42 Scripts + 28 Tests, including the new board-order and automation-echo cases. Four Armies, weapons and Champions generator checks passed. The cook list produced 20 entries.

## Rendered integration runs and investigation

Local editor-game DX12 loopback on a single RTX 4060 (8,188 MiB, driver 621.01). No shared-GPU scalability preset, no cook or compile during the campaigns. Tactical capture still sets the historical test-only AmbientCubemap override described in U02.4.1 and a 60 FPS ceiling. Do not equate these with stock packaged or two-machine results. Both choices exercise genuine combat in the established controlled campaign fixture. The optional test-only Arena selection sets the host board pool after return one, restores it on tactical entry, and requires the actual streamed asset on both peers before battle two. The attack itself, dice, casualties and victory are unscripted.

```powershell
python -B Scripts/test_network_match.py --tabletop --four-armies --art-of-war --champions --natural-revolts --tactical-artifacts --warband-chain --withdrawal --forest-chain --foundation --dice-fairness --timeout 4800 --capture-tactical 1600x900 --arena-neutral
# For reversed, replace the resolution with 2560x1080 and append
# --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5
python -B Scripts/dice_recovery_audit.py Saved/Diagnostics/NetworkMatch-90_f7ivl/Host.log --client-log Saved/Diagnostics/NetworkMatch-90_f7ivl/Client.log
python -B Scripts/check_four_armies_relaunch.py NetworkMatch-90_f7ivl --art-of-war --champions --withdrawal-save --archive-probe --resolution 1600x900
```

* **Normal 1600×900, initial physics correction** — `NetworkMatch-90_f7ivl`, 2370.93 s. Script passed, player 257 first. 204/204 physical, no retry, 197 unique ordered network IDs and values matched. 172 attacks resolved. Ruins 126/126, Arena 49/49 and Foundation 25/25, plus four outside those segments. Median roll cadence on Arena 17.9 FPS, range 16.8–37.1. Versus the historical 20/49 on the same board, this also reproduces the workload at low frame rate. It is not a seeded identical campaign. Peer survey pairs matched all 44 profiles over 2,304/1,920/2,304 cells, CRCs d865bfb5 / 903f6aab / abcba521. No navigation mismatch. One unconfirmed guest attack with one AP in Forest, later turns completed. Source 4 held one of twelve, sent eleven to 3, one returned at 6/17 with kit 32, ten occupied and none of those eleven died. Defenders withdrew one to 8. Carrier [4,13,32], capture [4,257,32]. Three recovery records. `FourArmies-05d3ve2z` passed BattleSave, BattleRestore and AtlasRestart with the disposable archive probe. The probe tests a controlled archived Legend and never enables elevation. Both game processes were stopped by the runner (exit 1). Peak sampled device memory 7,877 MiB.
* **Reversed 2560×1080 with 35/1/5, after navigation, shadow and streaming changes** — `NetworkMatch-g_az__pk`, 2558.98 s. **Failed** at the post-run withdrawal assertion even though all three battles completed. 234/234 physical with a single Ruins timeout retry (131D242849990D9EABBF2483994B397C, 25.14 cm/s and 59.469 deg/s). Arena 55/55 physical at median 28.0 FPS. 225 unique network records matched exactly, 196 resolved attacks. Same three survey CRCs and profile pairs, no movement mismatch or unconfirmed attack. Both peers stopped by the runner. Peak sampled memory 7,753 MiB. At 18:14:54 UTC frame 248 the defender opened the briefing. Frame 254 contained attacker Ready, a second defender WidgetSpawned, defender selection 37 and both Ready. The briefing screenshot showed Timberock. The authoritative exit and results showed site 5 (Grimrest). Original failing report retained.

### Additional corrections

* The host issued 162 premature missing-WorldMap errors while OverviewMap was being added to the world. Let the existing guarded initialization retry wait for a requested, nonfailed overview stream. A genuinely missing actor once visible still errors. No such errors on the reversed run. The external `NetworkMatch-zdbg55ri` NullRHI processes had exited without a report when checked again. Earlier isolated DDC runs hit severe shader and static mesh preparation gaps. In `NetworkMatch-e5oyu40d` two dwarf spear meshes took 141.56 and 168.94 seconds to build on the client, spanning the timeout. The current rendered peers used a working local Zen DDC. A warm pass does not certify an empty cache. No permanent timeout change.
* The normal and first reversed guests both logged a handled delegate ensure in `UBattleHUDWidget::UpdateEnemyStatFighterBinding` on replicated participant refresh. Reject dying actors, bind uniquely and explicitly detach on destruction even if the roll prompt pins the panel. The HUD automation fixture recreates an already-bound listener and checks removal.
* `USkaldMainHUDWidget::ShowPrepareForBattleDialog` destroyed and recreated the defender dialog when the opponent readied. Reuse the live prompt only for the same parties and source/target. Revalidate the chosen destination by site through SetRoutes. Binding lifetime ends when the dialog closes. The HUD test exercises 5 → 37, readiness refresh, route reorder, invalidation and reopening. The original withdrawal assertion remains unchanged.
* Host and client Inspection images showed a readable dice panel but deep Arena shade, with video-memory warnings. Increased the tactical-only shadow gamma from 1.18 to 1.32 while retaining authored camera overrides. Ultrawide still has dark miniatures in shade. The early Arena views were different, so a controlled luminance comparison is outstanding. Forest withdrawal screenshots show placed miniatures, health and selectable tiles. The automation LayeredCutaways fixture passed. A scripted selection is not proof of a continuous manual orbit, every occlusion layer or full input restoration.

### Terrain and crowd

* Rechecked the retained U03.2.2 Ruins B survey (`Ruins.json` in local evidence). Of 24 distinct clear but nonpreferred stands, the five stair cells are (15,16), (16,16), (16,17), (17,16), (17,17). None borders a preferred stand for the affected base groups. Small-base region 5 runs onto SM_Rock_Wall_1X1_Fol_188 at (16,18), height 319.35, followed by 146.60 at (16,19), a 172.75 cm discontinuity. The adjacent (15,18) and (17,18) fail base clearance. At the other end the wall at (16,15) reaches 302.61 versus landscape 136.48 at (16,14). Preserve the reviewed layout. A future duplicate should test moving the wall caps and checking continuous base clearance from both ends.
* Desert II `Skald.ProbeCrowd` in standalone NullRHI with VerifyMarch 1 and ApproachFilter 2 reproduced five waits (`Desert`). The geometric reverse distance could prefer a sequence requiring an illegal stop on a friendly body. `TrialRoute.h` now reuses validated directed costs to require a reachable landing within each action. If no full route exists under current occupancy, still allow a legal approach towards the front. The current move must pass the same production validator. SKALD2 distinguishes new recordings. Old SKALD1 replays use the original metric.
* Same 16-figure formation after correction (`DesertNav`), two in contact, routes 9 → 11 and waits 5 → 3. Both AI starters moved. IRN-01 moved its proposed landing from (36,18) to (38,18) and IRN-09 from (35,28) to (37,28). KIN-09 (13,25) and IRN-01 (35,19) had no reachable legal landing. The remaining IRN-09 (35,25) had two legal first stops but no complete route in the recorded occupied graph. These are snapshot results, not proof of sustained AI play. No MarchMismatch or ApproachMismatch. Replayed all five old and three new recordings. Both original and budget-aware planners are compared against independent all-pairs reference calculations on 1,000 directed random boards. No scenery, budgets or weapon reach changed.

## Final evidence after all corrections

All rows below use the final source and project settings. The historical, negative-control and intermediate runs above are separate. Local report IDs are directories under `Saved/Diagnostics`. Timing, test JSON, GPU samples, screenshots copied for review and peer summaries are under `Saved/Diagnostics/U0323`.

| Check | Actual result |
|---|---|
| UnrealBuildTool / UHT | Win64 Development Editor and Game exited 0, 9.75 and 63.07 s for the final incremental builds. UHT completed with warnings as errors. See SkaldEditor-refuge.txt and *-release.txt. The first refuge test compile failed C2672 on a TObjectPtr. Fixed with Get() and rebuilt. XGE unlicensed warning remains. |
| ReleaseDefault | 102/102, including PhysicalCadence, LayeredCutaways and expanded AttackFeedbackQueue. 70 clean and 32 warning successes, zero failures or not-run. |
| ReleaseMeasured / ReleaseChampions | 7/7 each. Six clean and one warning, then five clean and two warnings. Zero skipped or failed. |
| ReleaseBP | 19 checked in memory, no package saves. Zero errors, one Zen HTTP availability warning. |
| Portable | 31/31 MSVC C++17 /W4 /WX executables, plus 8/8 Desert replay files. 43/43 Scripts and 29/29 Tests via Python unittest discovery. All three generator --check commands passed. |
| Extended | 256/256 at each of 60, 30, 24, 20, 15, 10 Hz. 1,536 submissions, 4,224 dice, zero recoveries or incomplete GUIDs. 13 relaunch events (seven timeout, six non-timeout), seven invalid-face and six unsettled die decisions. Timeout describes the decision clock, independently of face validity. |

At 60 Hz the 704 faces in the 256-seed set counted 106, 103, 125, 106, 134, 130 for faces 1–6. Identical launches produced identical sequences at 30 and 15 Hz in this fixture. Do not pool those as independent trials or claim proof of fairness. No result-dependent tuning was applied.

### Final multiplayer

| Metric | Normal | Reversed |
|---|---|---|
| Run | NetworkMatch-070ytja4 | NetworkMatch-he8egw3v |
| Resolution, player first | 1600×900, 256 | 2560×1080, 257 |
| Latency, loss, jitter | 0/0/0 | 35 ms / 1% / 5 ms |
| Outcome, duration | Passed, 2421.59 s | Passed, 2818.50 s |
| Physical / submitted | 212/212 | 263/263 |
| Ruins / Arena / Foundation / outside | 119 / 52 / 37 / 4 | 169 / 42 / 46 / 6 |
| Median Arena roll FPS | 18.75 | 28.25 |
| Relaunch events | 1 unsettled timeout, 2 invalid faces | 2 unsettled timeouts for one die |
| Matched unique network rolls | 204/204 | 253/253 |
| Resolved attacks | 171 | 212 |
| Peak device MiB sampled every 10 s | 7790 | 7834 |
| Cold fixture | FourArmies-pc8zey3r | FourArmies-x0ace1cr |

The final two runs produced **94/94** fully physical Arena submissions. All 457 observed network ID/face sequences agreed in order, without duplicates or malformations. The 475 host manager submissions have a wider scope. The normal retry GUIDs were DCD735F14C607C5432A0EBBBD28C9931 (277.08 ms decision frame), E2193281442F639F20B6689D7DA46014 and 91813D83486495142D63C48A1A393A0A. Reversed GUID 02E3A0CA4FC71016AFFC08B4604D023A retried twice and still settled physically. No numeric substitution, mismatch, timeout disconnect or crash. As in U03.2.2 the runner stopped both peers (codes 1 after success). This is separate from clean package exits.

Both runs completed a 5 vs 10 capital revolt, 12 vs 3 populated neutral conquest and 11 vs 3 withdrawal engagement. All six peer survey pairs matched the expected 44 profiles and three CRCs above. The final normal attack 4 → 3 held one and sent eleven. One returned at 15/15, ten occupied and no attacker died. Defender exit 8 matched. Carrier [4,13,32], capture [4,256,32], two recovery records. Reversed 3 → 1 held one, one returned at 14/17, nine occupied, one died. Defender exit 2 matched. Carrier [3,13,32], capture [3,257,32], three recovery records. Both cold fixtures passed BattleSave, BattleRestore and AtlasRestart including the archive probe. Neither successful final engagement offered two defender routes. The real widget test, not the passing live run, covers changing a choice across a readiness refresh.

No recurrence of the guest duplicate listener or the premature missing-map error in the final logs. One normal guest TacticalUnconfirmed at 20:26:48 UTC. Roll 66758118453DA6CC9D6B299113FCE941 matched 2,6 on both sides at 20:26:43. The host resolved the prior attack at 20:26:44 and handed off at 20:26:48. There is insufficient request-level evidence to assign the unconfirmed follow-up to rejection, replication or a stale test observation. Reversed had none. Do not extend the watchdog to cover it up.

### Package and remaining limits

Fresh BuildCookRun via bundled AutomationTool with U03.2.2 arguments, fresh CookOutputDir and staging root in `M:\Skald-U0323-Fresh-20261229-145445`. 346.94 s, 3,948 cooked, seven platform skips, zero iterative skips, zero errors and nine Interchange mount warnings. Container.csv contained all 20 requested maps plus BattleMap. MapHashes.json records this stage. Do not mix stages across peers. Eighteen requested export hashes differ from the previous cook. This is not evidence of a geometry edit. All 17 protected source master hashes matched. Staged Skald.exe matched the local Game binary, SHA-256 `50bee270e2f621524bd8f7a60e5bff1edab0741ac1ca66be11e6b0540b26fe2b`.

Stock DX12 executable with no URL or gameplay flags, `-windowed -d3d12 -ForceRes -ResX=1600 -ResY=900 -nosound -unattended -seconds=60`, then 2560×1080, private UserDir and abslog per run. Both loaded Skald_Lobby with EditorDefault=0, FourArmies=1, ArtOfWar=1, Champions=1. PID 2152 exited 0 after 83.452 s, lobby load at 11.605 s, shutdown 8.757 s. PID 14936 exited 0 after 73.540 s, lobby load at 3.198 s, shutdown 9.111 s. Most shutdown time still follows log closure. No menu-driven packaged tactical multiplayer or separate-machine certification.

The previous DXGI_ERROR_DEVICE_HUNG did not reproduce in four full-quality-scalability campaign attempts. Arena screenshots still showed memory pressure and dark units against the floor. Aggregate sampled device usage near the 8 GiB limit does not establish a specific allocation failure. Keep the old RenderVelocities and sky-capture breadcrumbs, collect DRED/Insights and per-process residency on an isolated stock run. The capture harness has an existing ambient cubemap workaround. Test stock lighting separately. Final host and guest captures show matching initiative values, visible geometry, health bars and opposing result panels. Manual continuous cutaway, camera orbit and target-picking coverage remains open.

Next isolate the two-route readiness race in a fixed network fixture and correlate commands with authoritative acknowledgements. Exercise a separate empty DDC, prebuild lobby and campaign dependencies before connection, then compare first-travel mesh/shader stalls with the same cache warmed. Do not delete existing caches or lengthen production timeouts. Profile sustained mixed-base Desert turns before further AI changes. Retain original local boards and the U03.2.2 reconstruction instructions.
