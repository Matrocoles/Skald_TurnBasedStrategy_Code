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
| UE 5.5.4 UHT, SkaldEditor and Skald | Queued behind the existing U03.0 campaign runner |
| Unreal fixtures and Blueprint compilation | Queued behind both U03.1 builds |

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
