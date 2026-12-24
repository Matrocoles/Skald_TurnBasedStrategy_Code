# U02.7.3 validation — Tactical camera stability

## Integration

| Item | Verified value |
| --- | --- |
| Integration branch | `codex/skald-u0273-camera-integrated` |
| Incoming checkpoint | `bf68d31ded8312321e71d3635f79fd8ff25e1ac3` |
| Parent checkpoint | `96bf1d4d3d33ccaa4eae9b49233c09f154db22cc` |
| Baseline failure | `Saved/Diagnostics/NetworkMatch-na9f38zq`, attack 6 → 7, Argoth, Human host defender won initiative, Orc guest attacker waited |
| Exact streamed level | `/Game/Blueprints/Maps/ForestMaps/Skald_BM_Forest_Camp_01` |

The original incident had successful multiplayer checkpoints despite a sky-only guest frame. The incoming camera controller verifies the actual local view target and camera projection per battle travel session. It reframes the streamed grid provisionally, then uses deployed fighters for the final frame. A temporary local camera covers a missing player pawn until the camera rig is available.

Local integration changes in `Skald_PlayerController.cpp` keep replicated activation ownership separate from explicit camera selection. Previously, receiving a new active fighter could pull either participant into a close-up behind scenery. Ending a tracked activation releases that fighter's lock while retaining the view. Roster and grid selections still focus the selected fighter. Opening bounds use live, visible fighters. A fighter with a valid position can inform the opening view before its slot or grid arrives.

The old sky-only frame has no recorded pose, so its exact cause remains unconfirmed. In the successful runs both clients used the actual `Skald_PC_C_0` pawn and camera. Those runs did not exercise the temporary camera path.

## Builds and regressions

| Check | Actual result |
| --- | --- |
| UE 5.5.4 SkaldEditor Win64 Development and UHT | Passed. `Saved/Diagnostics/U0273-Editor-final.log` and UHT run in `U0273-Editor.log` |
| UE 5.5.4 Skald Win64 Development and UHT | Passed. `Saved/Diagnostics/U0273-Game-final.log` |
| Headless Unreal automation | 91 passed, 0 failed, 0 skipped. `NetworkMatch-tw5nw57q` |
| Portable C++ | 14 suites passed under MSVC C++17 with `/W4 /WX`, including `Tests/BattleOpening.cpp` |
| Python | 23 passed via `unittest discover` |
| Relevant Blueprints | 19 compiled in memory. Exit 0 and no commandlet errors. The individual compile status field is unavailable through this Python build. `U0273-Blueprints.log` |

The installed engine's `Build.bat` was empty. Both targets were built with its bundled .NET SDK and UnrealBuildTool. The build executor reported its existing XGE license warning and ran locally.

## Rendered original Argoth regression

`--camera-check` is an editor-only, single-battle synchronization fixture that selects the exact Forest Camp level and prepares valid ownership for route 6 → 7. It uses normal attack, selection and activation RPCs and authoritative initiative and attack dice. It may place test fighters within attack range and concludes the smoke battle after the required attack and handoff evidence. This is camera and synchronization coverage rather than a natural conquest test.

| Local evidence under `Saved/Diagnostics` | Resolution | Network | Tactical opener and role | Result |
| --- | --- | --- | --- | --- |
| `NetworkMatch-hp1_320p` | 1600×900 | Clean | Host defender | All 15 checkpoints and both rendered views |
| `NetworkMatch-4w8ub7bz` | 2560×1080 | Clean, reversed choices | Guest attacker | All 15 checkpoints and both rendered views |
| `NetworkMatch-monopybz` | 2560×1080 | 35 ms, 1% loss, 5 ms jitter, reversed choices | Host defender | All 15 checkpoints and both rendered views |
| `NetworkMatch-ghfr0aog` | 1600×900 | 35 ms, 1% loss, 5 ms jitter | Host attacker | All 15 checkpoints and both rendered views |
| `NetworkMatch-1fmph010` | 1600×900 | Clean | Host defender | All 15 checkpoints and both rendered views |

Inspected both peers at deployment, during initiative, while waiting after initiative, during the first attack roll, at first side handoff and after overworld restoration. Every completed forest run showed terrain and board geometry on both peers. Fighter meshes, selection markers and health indicators were visible across combat stages. Trees, rocks and the dice inset sometimes masked individual fighters, and some distant fighters were small. Terrain held its framing through dice presentation and the first side handoff on both peers. The overworld camera and HUD returned. Screenshots showed intermittent VRAM budget warnings on the shared GPU.

Every successful forest opening logged a provisional grid frame followed by a two-fighter frame and a verified view, with no unresolved opening. For example, in `NetworkMatch-monopybz` both peers used session `4f4e33e4-4842-3ee2-1969-bc836147a8ad`, pawn and view `Skald_PC_C_0`, and downward pitch −60°. The guest projected the fighter pivot at approximately (1280, 594) on the 2560×1080 render. The waiting guest's actual screenshot showed the forest in the corresponding run.

Additional preliminary runs were retained locally. `NetworkMatch-gbhxm8jy` passed the emulated 1600×900 Grimrest smoke. `NetworkMatch-ifzjcal7` and `NetworkMatch-flxqvek0` passed before the fixture pinned Forest Camp, drawing the Arena and Desert maps respectively. Arena screenshots showed scenery occluding parts of the fighters after automatic focus. The first fixture attempt `NetworkMatch-ts5wjw1_` reached Argoth with both opening poses verified, then stopped at the test-only capture gate while waiting for a fighter slot. The gate now checks for a live fighter. `NetworkMatch-0oy1m0iw`, `NetworkMatch-oz9m_82r` and `NetworkMatch-hfrd3e0d` timed out in strategic opening or placement before tactical travel. Those intermittent starts are separate from the rendered camera result.

## Subsequent natural battles

`NetworkMatch-_fy1zpcm` passed the 1600×900 natural revolt, neutral conquest and warband withdrawal chain with 35 ms latency, 1% loss and 5 ms jitter. Both peers logged a verified opening for each of three distinct battle travel sessions. The paired initiative, artifact inspection, tactical withdrawal and result screenshots showed the terrain, fighters or their markers, and the restored campaign board. The Arena's dim overhead geometry still obstructed parts of the close-up during a deliberate selection. Battle outcomes and campaign synchronization passed the existing authoritative checks.

The run command adds `--tabletop --natural-revolts --warband-chain --withdrawal --tactical-artifacts --capture-tactical 1600x900 --capture-dice --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 1800 --startup-timeout 120` to `Scripts/test_network_match.py`. See [the curated diagnostic evidence](Diagnostics/U0273-CameraEvidence.txt) for both peers' opening diagnostics.

## Reproduction and open checks

```powershell
python Scripts/test_network_match.py --tabletop --observe-sync --capture-dice --camera-check --dice-resolution 1600x900 --timeout 300 --startup-timeout 120
python Scripts/test_network_match.py --tabletop --observe-sync --capture-dice --camera-check --reverse-choices --dice-resolution 2560x1080 --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 300 --startup-timeout 120
```

Actual tactical order is recorded in each `BattleRound` line and follows authentic initiative dice. `--reverse-choices` changes strategic opening choices only. The harness checks screenshot presence and the expected route. Visual evidence still requires inspection.

Physical mouse and keyboard input remain open because the desktop control connection timed out twice. The rendered automation exercised explicit roster inspection during the natural chain. Separate-machine and packaged testing also remain open. For a manual pass, pan with WASD, rotate with Q/E and right-drag, zoom with the wheel, and select ally and enemy fighters through the grid and roster on each peer. Pan the waiting guest before the first attack and confirm that dice, HUD refreshes and handoffs respect that view. Repeat in a second battle without restarting the game. No Blueprint or binary asset edits are required for this integration.
