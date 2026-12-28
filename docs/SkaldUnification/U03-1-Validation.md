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
