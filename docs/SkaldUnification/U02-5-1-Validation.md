# U02.5.1 | Printed Atlas integration and validation

Validated base `8a1f31b75004ab5fd0a1efbe19effb2c8a2e551f` on `codex/skald-u025-maritime`. New branch `codex/skald-u0251-atlas-integrated`. Cherry-picked `39ce78f55600b8eac9b7eb36d6511a41fe4494a7` from `codex/skald-u025-printed-atlas` as `333cb2fa`. The sole conflict in `OverviewHUD.cpp` was resolved by retaining the maritime CanOrder, CanAuto, CanChart and VoyageToggle behavior. All existing local assets, settings, saves and the stash are preserved. See [incoming scope](U02-5-Atlas.md) and [maritime validation](U02-5-Validation.md).

## Actual board inspection

- `/Game/Blueprints/Maps/OverviewMap.OverviewMap:PersistentLevel.StaticMeshActor_1`, actor label `Plane`, uses `/Engine/BasicShapes/Plane`, material `/Game/Blueprints/Map/MapPNGs/Skald_Map_Upscaled_8K_Mat2`, direct base-color TextureSample `T_Skald_Overworld_8K` (8192 by 6144), default coordinate index 0. The separate streamed fog-plane actor with the same editor label was excluded by its actual material and level identity.
- Plane translation (20, -90, 0), zero rotation, uniform scale 80.25, local mesh bounds [-50,50] on XY, world board 8025 by 8025 Unreal units. The authored square surface stretches the 4:3 source texture; this integration preserves the existing authored board dimensions and measures pins in UV space so alignment is independent of the stretch. The actual in-game UV basis is Corner=(-3992.5,-4102.5,0), U=(8025,0,0), V=(0,8025,0). UV0 was read successfully in Development Editor on the plane. Its XY bounds fallback has the same orientation for this particular engine mesh. Packaged confirmation remains separate.
- The map actor initially had no tag. A byte-identical copy of the pre-edit local map was saved to `Saved/Diagnostics/U0251-OverviewMap-before-tag.umap` (SHA256 `2317784D7E112378D35507621C2CA19632D5B3DBAD0E93413B7BDD51D9038E87`). The first tag script found two actors by label and stopped without a write. The corrected script selected the uniquely verified actor by material and persistent level and saved only OverviewMap with `SkaldAtlas`. No engine asset was modified. Local map binary stays outside the publication. The tag uses the existing native resolver; for another local map, set this tag on the specific Plane.
- Exported the actual atlas texture for local inspection and plotted all 42 UV anchor centers on it. Each center is inside its printed holding, including the six capitals, with names, star centers, bridges and maritime arrows clear. A few capital tokens overlay decorative settlement artwork, which does not change the printed rule identifiers. The live rendered captures provide a second check against the actual material orientation.

## Build and validation progress

| Check | Result |
|---|---|
| Initial integrated UHT | Passed, `NetworkMatch-elrl3l8i` |
| Initial editor C++ | Failed on UE 5.5.4 `TObjectPtr<UStaticMesh>` ternary deduction; fixed with explicit mesh pointer type |
| Corrected editor build | Passed, `NetworkMatch-d8eucno2`, all 85 Unreal tests passed |
| Read-only asset inspection | Passed, `U0251InspectAtlas.log`, two deprecation warnings only |
| Atlas actor tag and texture export | Passed, `U0251TagAtlasRetry.log`, zero errors/warnings |
| Initial rendered opening | Passed, `NetworkMatch-gty7i_pd`, correct atlas orientation and manual then automatic placement. Legacy capture flag did not force full resolution. |
| Nine portable C++ suites | Passed, MSVC C++17 `/W4 /WX`. Corrected a constexpr warning for the invariant; 336 orientation checks passed. |
| Python suite | 17 passed |
| Live graph and anchor verification, normal Auto Deploy and battle return | Passed, `NetworkMatch-v849i76r`, 42 unique stable IDs, six capitals, 83 actual immediate edges, one delayed ocean connection, maximum XY projection error 0.5 units across both peers, both before and after battle return. Dice and settled public state matched. |
| First full-resolution atlas interaction | Reached North Up and Frayton clickable counter with correct ocean route card. `NetworkMatch-uitic5i3` was stopped after the board's southern edge remained clipped at the old maximum zoom and the Brell counter could not be reached in the overview capture. The camera zoom limit was increased only for printed maps. |

The new runtime verifier independently compares each stable-name anchor against the actual server UV frame and both replicated positions with a 1.5-unit tolerance. It verifies every live adjacency (including symmetry), capital/realm identity, stable unique IDs, and server SpawnedLocations at opening and battle return. The delayed ocean edge remains absent from immediate adjacency. No campaign rule was changed.

## Final corrections and regression results (22 December 2026)

- Printed boards now use a 6000-unit effective overview zoom limit when all 42 printed markers exist. This exposes the southern holdings at North Up without changing the legacy camera limit. `ASkaldPlayerCharacter` uses the same limit for normal zoom and restored camera state.
- `ASkaldPlayerState::ApplySelectedTerritoryToWorldMap` now clears the map selection on a replicated null selection. `AWorldMap::SelectTerritory` additionally clears a displayed active remote selection when that same remote player deselects. Both faults were reproduced in separate rendered tests and covered by the existing territory selection fixture. `NetworkMatch-hmf0bsui`, `7d2wknbx` and `7jgk3epu` preserve incomplete attempts.
- `ASkaldPlayerController::IsPrintedForeignDeploymentInspection` allows advisory inspection of another player's printed holding during placement/reinforcement. Inspection never selects an unauthorized deployment target on the server; the native HUD hides the foreign Deploy action and closes the local inspection correctly. Owned selection and the existing authorization rules remain enforced.
- The test driver validates real graph/anchor data, projects clickable troop counters, executes native widget handlers, observes keyboard motion and zoom, and verifies restoration and fresh-match state. The standalone atlas save uses a distinct `_AtlasLive` disposable slot. Blueprint verification now includes the lobby and start-game widgets.

| Final check | Actual result |
|---|---|
| UE 5.5.4 SkaldEditor Win64 Development | Passed, final rebuild `NetworkMatch-_9k7_zuc` (7 actions; 20.64 seconds). Initial UHT also passed. |
| All Unreal regression fixtures | 85 passed, 0 failed, 0 skipped (57 success, 28 success with warnings). Includes expanded selection fixture. |
| Nine portable C++ suites | Passed, including all 336 printed-anchor checks. |
| Python | 17 passed, final `python -B -m unittest discover -s Tests -p test_*.py`. |
| Blueprint compilation | 19 compiled in memory; zero commandlet errors/warnings, no packages saved. |
| Normal 1600x900 host/client, Auto Deploy, Engineering, Voyages, baggage | Passed, `NetworkMatch-gh_0vg4o`, both camera/route-card sequences, two campaign rounds, 28 opening batches and matching final public state. |
| Reversed 2560x1080 host/client, same workflows, 35ms lag / 1% loss / 5ms jitter | Passed, `NetworkMatch-1i_w3trx`, both camera/route-card sequences, two campaign rounds, 28 opening batches and matching final public state. |
| Normal live battle return | Passed `NetworkMatch-v849i76r` earlier in integration, both peers checked Opening and Return. |
| Reversed/emulated live battle return | Passed final `NetworkMatch-iksfnyev`, matching dice, result acknowledgement, resumed turn and public state. |
| Manual deployment and campaign progression | Passed `NetworkMatch-yv8x6uq2`, both rounds, legal fortification, invalid action rejection and matching state. |
| Standalone save/relaunch from existing validated sea-conquest fixture | Passed `ArtifactStandalone-5zharz31`, BattleSave and BattleRestore each exit 0. Atlas locations and postbattle ownership/custody checked against the restored data. |
| Same-process quit and fresh match | Passed `ArtifactStandalone-y35fxymu`, actual lobby/start-game widget flow, Auto Deploy, menu return, new human/AI match, 69 fresh reserve, manual five troops leaving 64; exit 0. |

All successful atlas multiplayer scenarios measured 42 unique holdings, six capitals, 84 canonical connections including 83 replicated immediate routes and the delayed Frayton/Killbrooke ocean crossing. Worst XY projection error 0.5 Unreal units versus a 1.5-unit threshold. Both perspectives agreed at opening and, in the battle runs, after restoration. No pin coordinate adjustments were necessary after observing the real texture and runtime board.

## Rendered evidence

The two successful DX12 offscreen Development Editor runs produced 44 full-resolution screenshots total. Both host and client North Up, route inspection, placement, Voyages and baggage captures were inspected. The board is correctly oriented and troop values are readily visible at both target resolutions. Selection can pan the board; North Up plus maximum zoom restores a full holding overview. The command tray partially overlaps the southern printed legend at maximum zoom, while the route cards expose those route types and the holding markers remain visible. Some pins cover decorative art or the edges of printed names; the authored marker centers remain within each holding. Actual widget clicks and projected counter clicks were exercised by the development driver. The driver injects WASD/E keys, uses the native Q rotation fallback where the offscreen input path cannot receive it, and calls the native zoom handler. Physical RMB drag and wheel interaction remain a manual check.

Local-only screenshot directories:

- `Saved/Diagnostics/NetworkMatch-gh_0vg4o/` (1600x900)
- `Saved/Diagnostics/NetworkMatch-1i_w3trx/` (2560x1080)
- `Saved/Diagnostics/U0251-AnchorSurvey.png` (all 42 anchor centers on the exported texture)

Each rendered directory contains `Host-Council-AtlasNorth.png`, `Client-Council-AtlasNorth.png`, `*-AtlasOcean.png`, `*-AtlasBridge.png`, `*-AutoDeploy.png`, `*-Voyages.png`, `*-BaggageLoaded.png` and other interaction captures. See [render evidence](Diagnostics/U0251-RenderEvidence.txt) for dimensions and runtime markers. The source publication excludes images and binary content.

## Remaining validation and operational notes

- The previous intermittent lobby travel stall did not reproduce: all final multiplayer runs reached LobbyReady and MatchIdentity. Startup still emits repeated temporary WorldMap-missing messages until the streamed level arrives. They recovered in these runs; a future failed travel should be correlated with streaming and identity checkpoints. This milestone does not establish that the intermittent stall has been eliminated.
- Multiplayer driver completion stops its own two processes after checkpoints (runner-stopped exit 1). Standalone scenarios exited normally (0). Separate-machine discovery, fresh packaged/cooked build and manual physical mouse interaction remain unverified. The selected local map's tag and texture are present locally; another checkout needs the corresponding actual content and `SkaldAtlas` tag if texture detection cannot uniquely identify the surface.
- Earlier maritime discrepancies and full natural conquest certification remain tracked in U02.5 validation. Atlas integration did not change those mechanics. The prior natural sea-conquest fixture is reused for save restoration; the new multiplayer atlas battle-return test is a controlled smoke scenario and does not independently certify a natural full match.
- Reproduction: `python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --build --rules-only --timeout 300`; `--tabletop --atlas --engineering --auto-deploy --capture-council 1600x900 --timeout 360`; repeat at 2560x1080 with `--reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5`; `--tabletop --atlas --auto-deploy --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 300`; `--tabletop --atlas --campaign-turns --timeout 300`. Standalone uses `Scripts/test_artifact_standalone.py` with `--fixture NetworkMatch-3ojw4g4d --postbattle --atlas --resolution 1600x900` or `--fixture NetworkMatch-gty7i_pd --atlas-restart --resolution 1600x900`.
