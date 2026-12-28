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

## Final status

**VALIDATION BLOCKED — USER ACTION REQUIRED**

The two serial campaign runs ended naturally through their runner, with widescreen failing and reversed ultrawide passing. U03.1 regression and targeted withdrawal persistence passed. Forest Camp's unreachable attack anchors remain a reproducible issue. No terrain, range, result or watchdog was changed.

The remaining product checks require control of a visible tactical session. The user took over the visible single-player window and the logs show battle completion, campaign return and clean exit. The movement preview, gold landing footprint, camera reprojection, four pace settings and peer interpolation did not have confirmed input evidence. A controlled selection, cache construction, hover and total frame-time comparison also remains open. Repeat those checks with `skald.VerifyMarch 1` on both peers first, then `skald.VerifyMarch 0` for the no-cook trace and leave `skald.MarchPace 1.0` after the pace sweep. The flag-free package passed lobby and direct tactical-map startup. A populated packaged tactical battle remains unverified.
