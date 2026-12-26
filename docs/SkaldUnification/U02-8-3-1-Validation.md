# U02.8.3.1 Measured Battlefield validation

Verified incoming commit `7ae9c10fc7ef07cee7098b49aa3ad4fb70375d47` directly descends from `2b13c43e68dc4ebe82b8ef6e9ef391e217c5ccd9`. Both combat flags remain opt-in. Existing work, saves and assets were preserved. The roster save marker alone cannot distinguish pilot revisions. Use disposable saves with consistent flags.

## Corrections and regression

- Reviewed Volume I deployment, 3D measurement, enemy contact and Friendly Fire before Cover, and Volume III printed base sizes and weapon data. The unchanged canonical catalog generator and fixed-face fixture cover 44 profiles and 52 weapons.
- The redirected target started with an unmeasured attack order, causing the visibility survey to return before checking the ally. The redirect now evaluates the actual target, resolves one Cover Check if necessary and stops before hit dice when fully concealed. The action is committed before these checks as in the existing pilot. The Unreal and portable fixtures cover blocker selection, unassigned-face rerolls, cover pass/fail and concealment without an extra roll.
- The candidate changed its version GUID but reused the name/version combination Unreal hashes. The previous pilot and uncorrected candidate both produced checksum `637984019`. The integrated code registers version 2 and produced `884175613`. Both a normal Four Armies client and a test peer with a mismatched network changelist were rejected with `OutdatedClient`. The older Art of War executable was unavailable for a direct peer test.
- UE 5.5.4 UHT and both Win64 Development targets succeeded. Final Unreal suites passed 96 default-mode tests (31 with warnings) and three flagged tests (one with warnings), zero failed or skipped. See `NetworkMatch-471qzawf` and `NetworkMatch-2t79mt0y`. The flagged group includes strict optimized assets, PrintedCombat and MeasuredField. All 18 portable C++ suites and 36 Python tests passed. The Blueprint commandlet checked 19 assets in memory with no resaves. The Python API could not report compilation status for every asset.

## Measured positioning and rendered matrix

Portable MeasuredField checked 1,936 ordered base pairs at **100 and 125 cm**, tangency, sweeps, visibility thresholds, 324 check sequences and concealed redirection. The 101.6 cm tabletop-inch scale is unchanged. The 125 cm Argoth board uses reserved slots and inward offsets. Oval rules geometry follows board X, while the model's cosmetic facing and world-space silhouette are independent. The automated suites do not establish rotated oval fit or continuous ramp and overhang support.

| Pair | Normal 1600×900 | Reversed 2560×1080 |
| --- | --- | --- |
| Kingsworn / Ironfist | `NetworkMatch-he3vrc9u` | `NetworkMatch-ozmdhdv9` |
| Runebound / Omenwood | `NetworkMatch-zjsegn6p` | `NetworkMatch-lmucgiv5`, final `NetworkMatch-xrtgjsj8` |

All runs passed actual lobby setup, tactical dice agreement and campaign return. Reversed runs used 35 ms lag, 1% loss and 5 ms jitter. The final Runebound/Omenwood telemetry matched anchors on both peers, reported clear bases and zero local XY pose error relative to the computed center. The worlds' reported centers differed by under 0.4 cm. The fixture tested one fighter per side, so dense mixed-base placement is still open. Rendered closeups showed readable horizontal bars, but terrain occluded one focused miniature in several initial shots. Geometry, moving-model alignment and camera visibility still require broader coverage. Evidence is under `Saved/Diagnostics/U02831` and the individual reports.

## Natural campaign and save evidence

`NetworkMatch-ug_hjcn1` finished the natural capital revolt and populated neutral conquest with reversed choices and network emulation. Peers matched 119 and 99 authoritative dice results. Site 18 reconciled eight defending points following the revolt, and site 1 returned eight attacking points and captured relic mask 32 after conquest. Eleven passing and six blocked Cover Checks appeared in the host trace, and play continued. This run preceded the isolated redirected-sight fix and version bump. `FourArmies-jtyi92h9` cold-saved, relaunched and reset its authentic fixture with all pilot flags on the corrected editor build, restoring eight fighters and ten recovery-report rows.

`NetworkMatch-526_cfrl` repeated the natural revolt and populated neutral conquest on the corrected combat build. Both sides recorded a legal one-point fighter withdrawal in the next battle. The defender withdrawal handoff logged a duplicate delegate ensure in `UBattleHUDWidget::BindToFighter`. Play continued past the ensure. Fighter and ability subscriptions now use unique bindings. The run was stopped after the third battle continued into round 29 or later, so its withdrawal-to-campaign reconciliation remains unverified.

## Packaged rendering and performance

Fresh Win64 cook and IoStore staging succeeded. Packaged DX12 lobby startup and quit passed twice (PIDs 18508 and 13244, both exit 0, `NetworkMatch-x7geb28d`). The editor-only multiplayer test driver is excluded from packaged runtime. The separate 1600×900 direct-map probe rendered the packaged forest terrain, grid and obstacle markers without a match payload. This checks the cooked tactical map's presentation. Packaged fighter combat and HUD interaction were not exercised.

| Direct forest map, 1600×900 DX12 offscreen | U02.8.2.1 | U02.8.3.1 |
| --- | ---: | ---: |
| Frame time median / p95 | 10.55 / 15.18 ms | 10.65 / 13.43 ms |
| GPU time median / p95 | 9.00 / 9.71 ms | 9.09 / 9.69 ms |
| RHI draw calls median | 3,176 | 3,147 |
| Wanted texture mips median | 183.56 MiB | 183.56 MiB |

CSV captures contain 305 numeric frames each, including startup frames. They used the same direct map and resolution. The concurrent headless test workload was not pinned. These captures describe the environment render, with no measured conclusion about combat queries or AI timing. Packaged lobby median was 4.71 ms, compared with 4.84 ms at readiness. Raw CSVs and local screenshots are under `Saved/Diagnostics/U02831`.

## Remaining coverage

After the HUD binding fix both Development targets built successfully. The default and flagged regression reruns passed 96 and three tests respectively (`NetworkMatch-23jvrxrd`, `NetworkMatch-i7z53nww`). The refreshed staged executable passed two more packaged DX12 smoke cycles (`NetworkMatch-un67dzqf`, PIDs 15336 and 10656, both exit 0). The fresh cook also refreshed local generated file open-order logs.

- Dense deployment of cavalry and beasts, live withdrawal on each edge, all four-edge pose comparisons and production AI congestion need dedicated stress tests.
- Physical and numeric hit resolution have live and fixture evidence respectively. Dedicated rendered Friendly Fire over multiple blockers, allied casualty attribution, alternate weapon hover and cover highlights, and the full elevated-melee matrix remain open.
- Terrain uses an approximate lane survey and sampled heights. Exact silhouettes, free oval rotation, continuous vertical support, flight and ladders, split Frenzy pools and full reaction ordering remain outside this revision. Keep live Legend elevation disabled.
