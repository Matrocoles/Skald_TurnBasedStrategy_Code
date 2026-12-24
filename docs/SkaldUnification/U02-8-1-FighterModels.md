# U02.8.1 Fighter Model Unification

Branch `codex/skald-u0281-fighter-models` starts from Legendary Warriors commit `8fc08a7bb7780b7ddc007a5170489785b7d05b3f`. The complete per-model inventory is in [FighterInventory.csv](U02-8-1-FighterInventory.csv).

## Sources and coverage

- Archive `M:/Skald Fighters - Current.zip`, SHA-256 `a7af060ed5a5874d8085834c18a4b7a874aed2c39f8dee5d1b55de79637f9ddb`. The archive was opened read-only and remains the original STL master. No files were extracted back into its directory.
- All 44 inputs matched the Volume III canonical profile name and faction in `SKALD_CANONICAL_DATA/fighters.json`. This includes 11 models per faction, all four Beasts, all four healers and all four morale fighters. The Cave Troll and Minotaur are present as models. Their runtime profile and actor definitions still need a separate verified roster binding.
- Zero missing canonical models, zero unmatched identities and zero byte-identical input duplicates. The duplicate check uses the raw STL SHA-256. It does not establish equivalence under rotation or alternate tessellation.
- `SkaldFighterPrep.py` was absent from the searched Downloads, source-document directory and project paths. The archive contained only the STLs. The replacement pipeline uses the installed Blender 3.0.0, Python and NumPy.

## Geometry and visual review

The 44 binary STLs contain 87,702,654 triangles in total, with 1,808,296 to 2,000,000 per sculpt. All have finite vertices and nonzero bounds. No zero-area triangles or opposing stored normals were detected. Source units are unlabelled. Conversion applies one trial scale of 0.04 metres per source unit and preserves relative sizes. It centers XY bounds and moves the lowest Z to ground level. No geometry was removed by a base-detection heuristic. The models broadly face the authored front in the paired studio views. Per-fighter Unreal forward-axis calibration remains open, and the script accepts a reviewed yaw table.

The first pass clusters vertices spatially, simplifies the separate derivative using Blender and recalculates normals. The resulting 44 meshes contain 46,395 to 188,536 triangles each. The 45,000-triangle target was missed on all 44. Derivative topology measures range from 5 to 184 connected components and 17,071 to 67,923 nonmanifold edges. Those counts describe the derivatives. The source inspection did not measure manifold topology. Fragmented edges and isolated components can be introduced by the clustering step.

Reviewed both studio angles for all four factions. The silhouettes match the filenames, including the Gryphon, Cave Troll, Minotaur and Ent. Thin bows, raised weapons and the Ent's branches need close-up checks against the masters before production optimization. Start the next topology pass with the Gryphon, Elven Mage, Minotaur, Battle Hog Rider and War Drummer, which have the largest derivatives. Use topology-preserving retopology with silhouette checks on protruding geometry. The current exports have one neutral material slot. A painting UV unwrap, named material regions and lower LODs remain open.

Preview PNGs, four labelled contact sheets, FBXs and raw logs are local under `Saved/Diagnostics/U0281-Fighters`.

## Unreal import and runtime boundary

All 44 FBXs imported into the separate `/Game/Skald/Fighters/Tabletop` content directory with names such as `SM_IRN_09`. The commandlet checked the imported axis dimensions against the Blender metadata, found the largest ground-pivot error was 0.55 cm, and verified one simple collision shape per mesh. The import script skips existing asset names. The first commandlet run found the normal static-mesh editor subsystem unavailable. The corrected importer performed collision queries using a commandlet-compatible instance.

`Skald_BattleGameMode.cpp` spawns fighter classes through each definition's `MeshClass`. `FighterPawn.cpp` uses skeletal components, animation and sockets for battle presentation when those are present. The new assets are static meshes. The live bindings stay on the existing fighter classes until skeleton or static-miniature presentation, sockets, pivots, collision and footprint fit can be reviewed together. The imports grant no new runtime profiles and change no stats, abilities or balance.

## Regression and battlefield preview

- UE 5.5.4 SkaldEditor and Skald Win64 Development builds passed. Unreal automation passed 93 tests, with none failed or skipped. Both Legendary Warriors fixtures remained in the suite. Python passed 23 tests and the Blueprint commandlet checked 19 assets in memory.
- The opt-in `--miniature-preview` flag overlays `KIN-03` and `IRN-03` on the ordinary Argoth battle fixture pawns on both peers. The display components follow the existing pawns. Selection collision, animations, combat authority and movement replication still belong to the legacy actors.
- `NetworkMatch-e9wbatb7` passed 15 checkpoints at 1600×900 with 35 ms latency, 1% packet loss and 5 ms jitter. `NetworkMatch-k4c37t63` passed the same checkpoints on a clean 2560×1080 run with reversed strategic choices. Both peers logged both mesh attachments. Foliage and boulders made some wide views unsuitable for judging exact mesh fit. The original Argoth sky-only defect did not recur in the inspected views.
- The final 1600×900 run `NetworkMatch-glogt9o5` passed all 15 checkpoints and captured both tabletop archer sculpts in close-up after handoff on both peers. Bows, silhouettes, health bars and selection rings were visible. The archer feet and rings overlap uneven rocky terrain in this fixture, so the ground-level mesh pivot check does not replace terrain and footprint calibration. The final binaries also passed 93 Unreal tests in `NetworkMatch-rgl22jnm`.
- This smoke test exercises fixture deployment, physical attacks, activation handoff and overworld return. Production placement and animation, unrestricted movement and selection, death, withdrawal, and network or packaged use of a production miniature binding still require verification.

## Reproduction

```powershell
python Scripts/stage_tabletop_fighters.py 'M:/Skald Fighters - Current.zip' Saved/Diagnostics/U0281-Fighters
& 'C:/Program Files/Blender Foundation/Blender 3.0/blender.exe' -b -t 4 --python-exit-code 1 --python Scripts/blender_tabletop_fighters.py -- Saved/Diagnostics/U0281-Fighters
python Scripts/fighter_contact_sheets.py Saved/Diagnostics/U0281-Fighters
& D:/UE5.5.4/Engine/Binaries/Win64/UnrealEditor-Cmd.exe Skald.uproject -run=pythonscript -script=D:/Skald_TurnBasedStrategy_Code/Scripts/import_tabletop_fighters.py -unattended -NullRHI -NoSound
```
