# U03.1 — The March of Armies validation

## Provenance and integration

- Integration branch: `codex/skald-u031-march-of-armies-integrated`.
- Verified source: `0470300c6db7c149cce2b8118f2400519ca134c9`.
- Verified direct parent: `d1a54abd2ed8e23ffce0e56f6501266cdf54f3d3`.
- Source received without conflicts. The incoming commit changes C++ and text only. Local modifications, existing binary assets and the original stash were preserved.
- Reviewed the [integration instructions](U03-1-MarchOfArmies.md). Cached previews remain advisory. The server runs its own search for movement commands. No separate gameplay rules, save migration or network protocol changes are introduced.

## Executed checks

| Check | Actual result |
| --- | --- |
| Portable C++17, MSVC optimized, warnings as errors | 29 passed, including LivingRoute, BattlefieldRegions and MarchField |
| MarchField | 40,500 comparisons against independent searches, 11,711 legal destinations and 1,582 Pendant-only |
| Python | 23 Tests and 28 Scripts tests passed |
| Catalog consistency | All three generation checks passed |
| UE 5.5.4 UHT, SkaldEditor and Skald | Passed after the existing U03.0 campaigns ended |
| Unreal fixtures and Blueprint compilation | 106 fixtures and 19 in-memory Blueprint compilations passed |

The portable logs are in `Saved/Diagnostics/U031/Portable/Results.log`. The portable verifier checks synthetic boards. It is independent of the real `skald.VerifyMarch` HUD comparison and does not establish runtime cache correctness.

## Preserved baseline and performance

The U03.0 widescreen run `NetworkMatch-y3_adi31` passed lobby, match identity, replicated territories, initial placement, natural capital revolt, populated neutral conquest and chain order. The third battle was active after two campaign returns. The runner is configured to start the reversed 2560×1080 run after widescreen. Both are dependencies of the U03.1 rebuild. Their logs and processes were left intact. No final withdrawal, cold restoration or fresh reset result had been produced at this checkpoint.

A U03.0 approach sample taken after the cook finished gave 263 host queries at 33.617 ms median and 61.551 ms p95, and 41 guest queries at 70.713 ms median and 90.071 ms p95. The sample covered live tactical progression and was not controlled for the same fighter populations or camera conditions as a future U03.1 run. The U03.0 logs do not contain independent selection, field construction, hover or frame timings. No matched speedup is claimed.

## Remaining runtime certification

- Run the actual Move HUD with `skald.VerifyMarch 1` on both peers. Inspect the movement boundary, golden round and oval bases, and inch markings through rotation, zoom and cancellation. Exercise ordinary and rough terrain, friendly pass-through with illegal friendly stops, enemy contact, Pendant, Iron Hedge, duplicate and invalid requests. Change occupancy, terrain, active fighter and battle and check for `[MarchMismatch]` or a stale destination. Painted reachability can remain stale until the next highlight refresh in the incoming implementation.
- Confirm movement interpolation on both peers with host `skald.MarchPace` at 0.5, 1.0, 1.5 and 2.0. Restore 1.0. Turn off `skald.VerifyMarch` before profiling.
- On matched battlefields, rosters and camera routes, capture selection, `Skald_MarchBuild`, `Skald_MarchHover`, `Skald_Approach` and total frame median and p95 separately with no cook running. Retain snapshot and search scopes to identify field invalidation costs.
- Complete the normal 1600×900 and reversed 2560×1080 campaigns with the original watchdogs and 35 ms latency, 1% loss and 5 ms jitter for the reversed run. Verify withdrawal and casualty reconciliation, cold save restoration and same-process reset. Automated command execution does not validate the rendered hover interface.
- Cook and stage to a separate local staging directory before flag-free packaged tactical play. Reuse the bundled UBT workflow. Keep packages, screenshots, saves and raw diagnostics local.

## Baseline follow-up

The U03.0 1600×900 runner returned exit 1 at the existing tactical watchdog in the third battle. It had already passed natural capital revolt, neutral conquest, two campaign returns and the chain attack order. The last combat was round 9 and the watchdog fired in round 13. The remaining IRN-01 defender was at (47,24). The host found a single legal attack anchor at (46,25) and no route to it. The client found no route from (47,24) to any attack anchor. The previous static survey placed those two clear cells in different traversal regions.

All 29 saved route captures reproduced exactly with the U03.1 portable TrialRoute executable. The final host recordings evaluated 57 traversable edges and 41 blocked edges without reaching an attack anchor. The captured client states likewise returned no destination. This confirms the logged search outcome for those board states. It does not determine whether authored collision, engagement, or battlefield layout is at fault.

The separate reversed U03.0 run started as `NetworkMatch-ety5b8vj` and reached legal tactical movement. It uses 35 ms lag, 1% loss and 5 ms jitter. Both queued U03.1 processes were alive and waiting for the serial baseline runner. No second validation pipeline was launched. Cook and staging directories for the eventual U03.1 packaged check can both be isolated with AutomationTool's `-CookOutputDir` and `-stagingdirectory` options.

The widescreen authority separately accepted one 1-point withdrawal on each side before the stall. The host log records capacity 3 into site 33 for the defender and capacity 11 into site 10 for the attacker. Both peers issued their requests through the visible withdrawal control. This is tactical withdrawal evidence. The third battle did not reach the subsequent campaign reconciliation checkpoint.

The existing Iron Hedge Unreal fixture now also checks the cached approach against a fresh route, invalidates and restores the landing through grid occupancy, and probes a duplicate command during movement. These added assertions are pending the queued build and test run.

The reversed U03.0 run ended at the original watchdog in round 31 of the opening capital revolt, four rounds after its last combat progress. Its two remaining fighters were at (23,26) and (47,22). The last host search reported no legal attack goals. All 32 reversed route captures replayed successfully. Both baseline runs left the full continuity gate unfulfilled. Their result summaries were copied to `Saved/Diagnostics/U031/Baseline-Forest-*.txt` before starting U03.1 UHT.

## U03.1 Unreal results

Both Win64 Development targets and forced UHT succeeded with UE 5.5.4 bundled UBT. The only build system warning was the unactivated XGE license. Default 98, Measured Battlefield 4, and strict optimized Champions 4 passed, with zero failed or skipped. The expanded Iron Hedge fixture passed in the Champions run. The Blueprint commandlet compiled 19 in memory, with zero errors and warnings.

The 1600×900 U03.1 campaign began as `NetworkMatch-m6pikng0`. It passed lobby, identity, territory agreement and deployment, and reached tactical approach moves. For the Ruins opening, restricting the host samples to KIN-01 with five enemies and excluding baseline cook time gave U03.0 54.54 ms median / 151.55 ms p95 (8 samples) and U03.1 43.93 ms / 52.85 ms (87 samples). Maps, initial fighter counts and resolution matched, but positions differed and the baseline sample was small. This is an approach-query comparison only. Selection, field build, mouse hover and total frame data are pending.

Interactive DX12 startup at 1600×900 rendered the main menu and logged `skald.VerifyMarch = "1"` in a separate local process. Windows capture and focus inspection worked, but repeated clicks and a keyboard probe did not change the menu. No interactive tactical hover, camera, pace sweep or peer interpolation is certified by this startup. The offscreen campaign is independent.

## Isolated package, cold restoration and single-player evidence

- AutomationTool succeeded with all cooked, staged and archived outputs under `Saved/Diagnostics/U031/PackagedValidation`. The cook reported 0 errors and 9 Interchange mount warnings. The flag-free DX12 Development archive entered the lobby with Four Armies, Art of War and Champions enabled and exited 0 (PID 8752, `NetworkMatch-4dtvg83c`). This smoke test did not enter packaged tactical combat.
- `check_four_armies_relaunch.py NetworkMatch-y3_adi31 --art-of-war --champions` used the preserved U03.0 neutral-conquest save under the new U03.1 executable. BattleSave, BattleRestore, and AtlasRestart all passed in `FourArmies-1l_1yvyn`. This covers the postbattle fixture and same-process fresh manual deployment, with no populated Legend records. It does not cover a post-withdrawal save from a completed U03.1 chain.
- The developer took over the separate, visible single-player test window. The log recorded a tactical battle ending in the player's favor (one attacker and six defender casualties) and a return to the campaign. No `[MarchMismatch]` entries were present through the observed session. This does not by itself count hover queries or verify every interactive scenario.
- The automated U03.1 widescreen run passed the capital-revolt checkpoint and began the populated neutral conquest. The reversed scenario is in the serial runner after widescreen. No duplicate was started. The cook competed for local resources, so samples from its runtime were excluded from the reported approach comparison.

The widescreen host and guest renders from `NetworkMatch-m6pikng0` show the Tundra neutral battle, health bars and identical initiative faces 5 and 6. The guest view shows its Activate control. As in U03.0, a floating die partially covers the host's initiative label. These are screenshots of initiative and selection, without a movement hover.

A second no-cook approach comparison used the Tundra neutral encounter (initial 12 versus 3) and the same fighter and enemy count within each peer's sample. Host KIN-01 against three enemies: U03.0 33.48 ms median / 47.14 ms p95 (158 queries), U03.1 34.61 ms / 48.77 ms (174). Guest RUN-01 against twelve: U03.0 70.71 ms / 90.07 ms (41), U03.1 77.06 ms / 94.49 ms (41). Tactical positions varied. These samples do not establish an approach speedup or measure the hover cache, which the driver does not exercise. The single-player window later exited normally without being stopped by the validation runner.

Widescreen then passed neutral conquest and chain order. The campaign applied a second return (token `5eda1b71-4bf0-53d8-c6f8-fcad3f836a1c`), and a legal 11-point chain attack began from territory 1 into territory 3. This is the start of the third battle and remains an intermediate checkpoint.

### Widescreen final result

The U03.1 1600×900 run ended with exit 1 at the unchanged tactical watchdog in round 17 of Forest Camp's third battle, four rounds after the last combat progress. Both sides had completed tactical withdrawals, but the battle never returned for campaign reconciliation. Authority recorded one point withdrawn to site 7 on defence and one to site 1 on attack.

All 32 U03.1 widescreen route captures reproduced. The last recorded KIN-01 searches had two legal attack anchors, (46,25) and (46,27), in non-spanning survey region 6. The remaining defender at (47,26) was in region 0. Both peers found no verified route from their current positions. This is a recurring battlefield/connectivity issue across U03.0 and U03.1. The evidence does not justify changing legal range, terrain traversal, or watchdog rules.

The serial runner then launched reversed 2560×1080 as `NetworkMatch-k0q_kr5a` and passed its lobby, identity, territory and deployment checkpoints.

The packaged executable also loaded Forest Camp directly at 1600×900 with DX12 offscreen and without gameplay flags (PID 10556, exit 0, `PackagedValidation/FlagFreeForestMap.log`). This is a cooked tactical-map smoke. It did not populate a battle or exercise movement.

Reversed 2560×1080 passed the opening capital revolt and recorded a campaign return before starting populated neutral conquest. The two rendered Skarlstorm captures show the same confirmed initiative faces (2 and 1), the fighter portraits and HUD. A floating host die still partly obscures the initiative title, and the guest capture shows a 13.805 MB video-memory budget overrun while rendering both peers on one GPU. The captures do not show the movement ribbon.

### Reversed ultrawide final result

The 2560×1080 reversed run `NetworkMatch-k0q_kr5a` completed with exit 0 under 35 ms lag, 1% packet loss and 5 ms jitter. It passed all eight runner checkpoints through `WarbandChainComplete`, including 28 opening placement batches, the capital revolt, populated neutral conquest and the chain attack. It recorded three campaign returns and accepted one 1-point withdrawal per side in the third battle. The final battle reported one attacker and two defender casualties, and the campaign emitted the restored warband records and a dedicated post-withdrawal save. The cold-relaunch check against the new save was then started separately.

The new post-withdrawal fixture passed `BattleSave`, `BattleRestore` and `AtlasRestart` at 2560×1080 (editor runtime, `FourArmies-mtiin9_g`). This verified cold restoration of postbattle artifact custody, warband state and Fate, and return to the lobby followed by fresh manual deployment. The fixture has no populated Legend records.

## Follow-up validation on 28 December 2026

**VALIDATION COMPLETE — ISSUES FOUND**

The earlier input permission blocker was lifted. The new sessions used disposable user directories. No developer save, map, collision, range, combat rule, timeout or outcome was changed. The two campaign outcomes above still stand. This follow-up exercised individual battles and did not retry or certify the failed widescreen campaign.

### Rendering and movement

- Found and fixed a repeatable window offset in `UBattleHUDWidget::NativePaint`. The cached player host could include desktop coordinates while Slate painted in the game window. In the first 1600×900 captures the gold endpoint was near (1098,488) instead of (618,422) on the guest, and (1372,471) instead of (891,404) on the host after orbit. Project the world path, inch ticks and base outline into the same full-viewport root using its local dimensions. Server paths and destination selection are unchanged.
- DX12 `Ruler` at 1600×900, ordinary opening. The guest's 3.68-inch move showed three inch ticks, 3.68 MOV and 0.32 unused. The ring was near (704,581), then (898,509) after orbit and zoom, consistent with the projected raised endpoint on each frame. Cancel cleared the ribbon with both actions intact. The background host logged a legal 3.79-inch route but its capture showed the withdrawal hint instead. The viewport hover and physical cursor can compete in overlapping windows.
- DX12 `Oval` at 2560×1080, reversed choices with 35 ms lag, 1% loss, 5 ms jitter. KIN-08 against IRN-01 on Forest Camp. The mounted host showed an oval, 6.88 inches / 6.88 MOV / 0.12 unused and a rotated, reprojected endpoint near (1098,772). The guest first reported no legal route at the projected location. Orbit yielded 1.23 inches / 2.47 MOV / 1.53 unused with a visible round ring. Difficult travel cost is computed before display rounding. **Visual failure** — the guest deployment and waiting frames had fighters against sky. Tents appeared without ground in the zoomed view. Rocks and vegetation were visible by the attack capture. The opening camera's screen-coordinate check passed despite this. A successful overlay does not certify visible terrain.
- Both peers ran `skald.VerifyMarch 1` during the correctness runs. No MarchMismatch was logged. After cancelling, the cell stayed unchanged and AP stayed at 2 on both sides. Following the first actual move of each subject the next preview started at its new cell. Host/guest stop counts were 24/27 (Ruler) and 92/1 (Oval). This covers origin invalidation. No claim of exhaustive mutation coverage for moving blockers, Pendant or Iron Hedge.
- Host pace sequence 0.5, 1.0, 1.5, 2.0, restored to 1.0 on movement 5. First four Ruler routes were 374.12, 375.77, 385.17 and 278.75 cm. Host first-to-last observed movement times were 759, 357, 228 and 106 ms. Oval's first three near-equal 125 cm routes took 225, 133 and 72 ms by the same sampling method. These are per-frame observations, not full input latency or exact duration. Intermediate poses occurred on both peers. Matched by ordered side and destination, 18/18 Ruler and 21/21 Oval stops agreed in XY to logged precision and within 0.01 cm in Z. Guest completion timestamps trailed by 2–88 ms and 0–119 ms respectively. Very short moves had as few as two sampled guest positions. Smoothness on independent displays is still a human check.
- Populated cooked-content test. A local Development-only build ran the existing network driver against the isolated U031 cooked archive. The ordinary package excludes this editor driver. The temporary copy omitted editor-only scripted roll hooks unused in these encounters. The harness used the Argoth opening fixture for Oval, real commands, attacks and casualties. The mounted fighter won naturally after the last 4 damage reduced the defender to 0 HP. Host returned to Attack with sites 6 and 7 owned by 256 and counts 1 and 4. This is one cooked tactical return, not a flag-free stock-package multiplayer certification. The temporary driver was removed from the source tree and the ordinary Game target rebuilt. No diagnostic executable is for distribution.
- Windows desktop input automation could not start its helper. The development probe used Unreal Slate pointer events, the viewport mouse path, the Move handler, camera orbit/zoom and controller cancellation. Captures are real engine renders. Physically test the actual button hitboxes, wheel, RMB drag, cancel binding, rapid pointer motion, focus changes and subjective smoothness on each active window. The guest's first hover and background host hint warrant special attention. No physical operator is required to replay the route files.

### Matched timings

`Profile` used two simultaneous DX12 windowed Development peers on one machine, 2560×1080, Forest Camp, one fighter per side, reversed and 35/1/5. No cook, packaging or build ran during collection. Both processes logged Verify=0 before sampling. Cap 60 FPS, ray tracing disabled, shadows/GI/reflections/textures at 1 and ambient cubemap off. MegaLights warned about unavailable ray tracing. Earlier full-quality dual-window tests raised VRAM warnings. These timings include shared GPU contention.

Median / nearest-rank p95 in milliseconds. Each seat repeated a fixed position and destination 24 times. Host KIN-08 (47,24) to (47,26), 3 stops. Guest IRN-01 (0,24) to (2,26), 17 stops. The seats are different workloads.

| Operation | Host | Guest |
| --- | ---: | ---: |
| Reselect active fighter via controller | 2.0781 / 2.2880 | 1.0691 / 3.1631 |
| Cold local movement field and stop list | 0.0971 / 0.2783 | 0.1982 / 0.9274 |
| Cached hover, mean of 64 per sample | 0.00711 / 0.02025 | 0.00477 / 0.00849 |
| Same destination warm preview | 0.0071 / 0.0076 | 0.0047 / 0.0076 |
| Independent uncached MeasureMove | 0.04235 / 0.0532 | 0.1224 / 0.2067 |
| Full TrialRoute approach | 63.067 / 79.409 | 51.5785 / 77.341 |
| Wall frame interval, 1009 / 840 frames | 16.941 / 26.855 | 18.792 / 32.752 |

3,072 legal cached queries. All 48 paired paths and Pendant decisions matched. Selection excludes physical input latency, hover excludes Slate paint, and frame intervals include the cap, driver and logging. The dominant synchronous cost is the full attack-position search, even with one opponent. Profile node legality, repeated footprint sweeps and reverse-flood work before optimizing. This is a within-build comparison. No historical U03.0 matched selection/field/hover/frame trace exists. Do not infer a version-to-version speedup from the fresh-query column. The populated Tundra approach comparison above remains the historical baseline.

### Forest Camp redesign evidence

**Reproduction.** Original 1600×900 third battle, `NetworkMatch-m6pikng0`, round 17. Keep its 32 recordings immutable. All 32 reproduced using the existing TrialRoute replay executable. Run `python Scripts/diagnose_march_routes.py Saved/Diagnostics/Battlefields/FB0E1EF641D77D16701FA496196348BE/Group-0.csv Saved/Diagnostics/NetworkMatch-m6pikng0` locally for per-recording JSON lines. The script accepts failed reverse-flood tapes only. It traces recorded positive in-budget edges backwards from legal resting attack positions. Zero means rejected, with no per-edge cause in SKALD1. Unqueried edges are unknown. Survey heights are an independent comparison.

**Map evidence.** Direct Forest Camp Selected Viewport PIE under NullRHI with `-SkaldMarchTerrain` and `Skald.ValidateBattlefield` produced 2,304 center traces. Group 0 SHA-256 `0D6B48AD7C4A8AA8D15E77B270AD708297F96CAC206342D05589B1869443C028` matches the previous survey. Grid 48×48, indices 0–47, pitch 125 cm, one height layer. The hard absolute vertical limit is 125 cm. A trace hit does not guarantee legal placement. `SampleCellAt` uses the first blocking WorldStatic hit. `FPlacement::Clear` checks swept printed bases against static/obscured cells and bodies. Attack anchors need a legal stop, enemy reach and a legal profile. A large connected deployment area alone cannot guarantee attack access.

- 1,970 landscape hits, 155 on SM_Cliff_07, 120 on SM_Cliff_03, 29 on SM_Cliff_01, 28 Cube and 2 SM_Cylinder. 698 rough cells. All 79 direct resample differences over 0.1 cm were already static-blocked. One ray per center cannot describe undercuts, traversable space beneath overhangs or collision across the entire footprint.
- Group 0 (includes KIN-01 and IRN-01) had 107 static exclusions, 147 further base exclusions and 2,050 clear anchors. Of 32 regions the largest holds 1,911 anchors. Disconnected examples include 63 on Forest_Cliff_03_C_276 at x21–27/y23–34, another 8 on the same actor at x20–23/y30–35 and 12 on Forest_Cliff_01_C_317 at x3–7/y38–40. Bounds are envelopes. Region numbers are local to a profile group.
- Groups 1, 2, 3, 6 have 27 regions and groups 4, 9 have 33. Each has 1,986 clear anchors, largest 1,851. Groups 7 and 8 have 27 regions, largest 1,911 of 2,050. Group 5 (Runebound foot profiles) is most fragmented at 70 regions and largest 1,792 of 2,050. Surveying all 44 profiles is important when validating the redesign.

**Attacker.** All 16 host records, ten distinct KIN-01 starts in region 0, found only (46,25) and (46,27) against IRN-01 at (47,26). Both stand on `Forest_Cliff_06_C_254 / SM_Cliff_07`. Their 13-cell reverse reachable area is exactly region 6. Rows y24 and 25 contain x45–46, y26 and 27 x44–46, y28 x43–45. All 36 recorded incoming edges from outside cost zero in the tape, none was merely over budget. All 36 fail the independent vertical check (absolute differences 128.69–347.50 cm). Narrowest examples are (47,24)→(46,25) 128.69, (47,23)→(46,24) 142.79 and (42,28)→(43,28) 148.28 cm. The drop (47,22)→(47,23) is 447.58 cm. The last host record also logged five sweep failures in the whole search. An allowance increase alone cannot connect this shelf. Adjacent (47,25) and (47,27) are contact/transit only, not stops. The 128 cm round diameters exceed the 125 cm center spacing. Do not infer that either adjacent cell is a legal attack stand.

**Defender.** 12 guest tapes started at (47,26), four at (47,22). Across all 16, 15–30 goals and 1,831–1,866 reverse reachable anchors excluded their respective start. In the final record, 19 goals in group 0 region 0 reached 1,852 anchors. The only recorded edge from (47,26) into that set was (47,27), rejected in all 12. This is a different issue from the cliff shelf. The landscape rises or falls only 11.91 cm here, both new peer surveys permitted vertical traversal, and a new IRN-01 actually walked (47,25)→(47,26)→(47,27)→(46,28). Do not classify that lane as permanently impassable. Capture contemporaneous per-edge reject reasons, dynamic bodies and cached heights on the next populated reproduction. A zero callback cannot distinguish an old local height sample from swept occupancy.

**Streamed peer comparison.** The second 1600×900 editor-game pair (`SurveyPeers`, KIN-08 vs IRN-01) also finished naturally and both recorded the same sites and counts as Oval, then resumed player 256. The foreground cliff hid the guest's miniature before orbit. After orbit, the landscape, round landing ring and 1.23-inch preview were visible. The `Profile` pair also showed ground at deployment with gaps around its edges. The cause of the intermittent sky capture remains open. Compare cooked landscape streaming, render readiness and camera occlusion separately from route validation.

- New editor-game surveys under each role's `Saved/Diagnostics/Battlefields` used the same map at first local preview, not simultaneous poses. Host `90DA3A3E498BA1E2DC91E797C73F142D`, guest `9595923A4A9961453F7129A3E0857C75`. Block, rough and preferred flags matched for all ten groups. Group 0 regions matched. Some live retraces hit fighters and camera pawns, including a camera pawn above (47,26) on host. Treat the retrace as observation, never overwrite terrain with it.
- The host grid origin was (−1851.077, −3922.623, −2391.810), guest (−1851, −3923, −2392) cm. `AGridOverlayActor::OnRep_ReplicatedMovement` refreshes the origin. The offset is consistent with transform quantization. On SM_Cliff_03, (24,24) differed in cached height by 34.16 cm. The only differing vertical mask pair was (23,32)↔(24,33), 125.09 cm on host versus 124.09 on guest. Group 5 had 70 versus 67 regions. No evidence connects this particular edge to the round-17 stall. Before making any network change, test the same collision sampling with exactly matching origins and compare authoritative movement costs, including group 5. Avoid a tolerance that silently changes the rule.
- Redesign priority: first separate the eastern cliff shelf from legal engagement space or supply genuine full-base approaches, then review the central cliff seams and small islands. Check walkable collision against art at both edges of every proposed corridor. Preserve intentional blockers and difficult terrain. Verify attacks can be approached from both sides under occupancy, with round and oval fighters, before retesting the original campaign. Survey `vertical_mask` bit index is `(dy+1)*3+dx+1`, excluding center. No map edits were made.

### Test scope and replay

- Rebuilt with UE 5.5.4 bundled UBT after removing the local packaged harness. Internal UHT and SkaldEditor / Skald Win64 Development succeeded. XGE ran standalone with its existing license warning. Isolated automation returned 98/98 default, 4/4 Measured and 4/4 Champions with strict optimized assets. Of the 106 executions, 31 + 1 + 2 succeeded with warnings, identical counts to the earlier reports. Zero failed, skipped or in progress. All 19 campaign Blueprints compiled in memory. Reran 29 existing portable executables, 31 Scripts and 23 Tests Python tests including three new route diagnostics tests. No asset saves.
- Local evidence root `Saved/Diagnostics/U031/Live-174514/` includes EditorFinal.log, GameFinal.log, Check*/Run.log, Survey.log, replay.txt, cuts.jsonl, Wide, Ruler, Oval, Profile and SurveyPeers. Roles have separate logs and PNGs. Keep these files local. Test windows were closed after their individual probes. The profile session ended after sample collection and is excluded from battle-completion evidence.
- To repeat with editor-game peers, start the existing network driver with distinct user and log directories, host on `/Game/Blueprints/Maps/Skald_Lobby?listen`, guest on the paired loopback port, and `-SkaldNetworkMatch=Host` or `-SkaldNetworkMatch=Client`. Use `-game -SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions -SkaldAutoDeploy -SkaldCameraCheck -SkaldTrialA=KIN-08 -SkaldTrialB=IRN-01` on both. Provide separate absolute prefixes for `-SkaldMarchProbe=<prefix>` and `-SkaldDiceCapture=<different-prefix>` per role. The opt-in probe takes the first available legal approach per local side, drives preview/camera/cancellation and resumes ordinary driver play. Add `-SkaldMarchTerrain` for the one-time per-seat editor survey. For timing omit terrain and add `-SkaldMarchProfile` on both. Check both log headers for Verify=0. Use `-SkaldReverseChoices -PktLag=35 -PktLoss=1 -PktJitter=5` for the reversed condition. The fixture pins territory 6→7 and the roster, not physical initiative outcomes or tactical spawn directions. End disposable windows after the intended checkpoints.
