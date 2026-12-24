# U02.8.2 Four Armies integration validation

## Build and automated checks

- Integrated verified `bd6b69945b0b7697e76f34345436a152a77a00b9` on `codex/skald-u0282-four-armies-integrated`. Preserved the local worktree and legacy asset bindings.
- Unreal Engine 5.5.4 generated reflection code and built both SkaldEditor and Skald Win64 Development. Corrected a pointer type mismatch in the new runtime binding assertion. The XGE license warning fell back to standalone execution.
- Unreal automation passed 94 legacy-mode tests and the separate flagged `Skald.FourArmies.Catalog` fixture, with zero failures or skips in each run. The flagged test checks the native display binding and ground pivot for all 44 fighter IDs and rejects an incompatible roster save.
- All 16 portable C++ suites, 23 Python discovery tests and four catalog generator tests passed. `Scripts/generate_four_armies.py --check` reproduced the catalog. Portable budget checks cover each faction and budgets 1–120. This establishes budget feasibility, with live AI decisions requiring separate verification.
- The Blueprint inspection commandlet checked 19 campaign packages in memory and saved none. Its Python API could not expose compilation status for every checked Blueprint.

## Asset pipeline

The archive was read without modification. Human Archer (KIN-03), Cave Troll (IRN-09) and Minotaur (RUN-09) were processed first. Their neutral studio views retained the distinctive silhouettes and weapon shapes. Unreal imported the three portraits and all three mesh LODs per pilot. Corrected Blender 3.0 mesh access after decimation and provided a simple collision box for derivatives missing automatic collision. Pawn capsules continue to own selection collision.

The batch generated and imported 37 complete derivatives with UVs, portraits and three LODs. IRN-11, KIN-08, KIN-11, RUN-01, RUN-02, RUN-06 and RUN-11 exceeded at least one triangle cap. They retain the original imported mesh paths. Faction contact sheets, per-model triangle counts, pivots and conversion logs are local under `Saved/Diagnostics/U0282-Trial`. Smart projection supplies initial painting UVs. A painted-material review and detailed UV quality sign-off are outstanding.

## Rendered multiplayer

The normal 1600×900 run `NetworkMatch-afopnrmy` passed, including both peers' native model bindings, tactical attack, dice agreement, battle report, overworld return and public state reconciliation. I inspected actual host and client closeups. Both showed terrain, distinguishable grounded miniatures, selection tiles and health bars. Health bars remain angled, grass partly obscures the bases, and both processes reported video memory pressure during the capture. The run used two processes on one machine with DX12 offscreen rendering.

The first 2560×1080 run `NetworkMatch-k8hc7uy5` used reversed choices, 35 ms latency, 1% loss and 5 ms jitter. All gameplay checkpoints passed. The run failed its evidence gate because the host closeup was missing. The fixture previously waited until handoff to focus and render, which left a peer vulnerable to a second handoff or battle completion during the capture delay. It now takes the closeup before issuing combat input and checks handoff independently.

The rebuilt fixture passed all checkpoints and captured both closeups in the repeat `NetworkMatch-wy4yj4nh` at the same resolution and network settings. I inspected the host and client waiting, closeup and return views. Both peers rendered Argoth terrain and fighters and returned to the printed atlas. The ultrawide closeups also showed angled health bars and partial foliage occlusion. The two runs exercised the Kingsworn and Ironfist pairing. Runebound and Omenwood were covered by catalog and native pawn binding checks, with live lobby selection and combat still to verify.

Flagged headless scenarios passed defender retreat (`NetworkMatch-vxyqgpqi`) and controlled revolt and neutral progression (`NetworkMatch-neffxtpq`). Both Unreal fixture groups also passed again after rebuilding the driver and importing the derivatives (`NetworkMatch-vv0619fn`, `NetworkMatch-c0c9x1y4`). These checks leave natural revolt combat, populated neutral conquest, active Legend eligibility, post-battle artifact custody, same-mode disk save/relaunch and fresh-match reset in roster mode open. The rendered runs used the smoke fixture, with no complete-match certification.

## Compatibility and tabletop limits

`Skald.cpp` registers a roster-specific network version when the opt-in flag is set. A live legacy client was rejected by a flagged listen server with `OutdatedClient` before joining. Logs are local under `Saved/Diagnostics/U0282/ModeMismatch-*.log`. `SkaldSaveGame` schema 5 stores the mode, blocks incompatible snapshots on load and prevents replacing a slot that belongs to the other roster mode. Existing unmarked saves are legacy saves. There is no migration between roster modes.

The catalog maps all 44 printed profiles to local model IDs. First-weapon rules and provisional grid distances are still adapters. Secondary weapons, minimum range, printed base geometry, faction and fighter abilities, feat unlocks and live Legendary elevation require further implementation. Keep the opt-in flag while those gaps, the live campaign coverage and a fresh packaged cook remain open.
