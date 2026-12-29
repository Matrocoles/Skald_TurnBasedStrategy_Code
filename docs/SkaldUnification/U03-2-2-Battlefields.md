# U03.2.2 — The Battlefields of Skald

Integration candidate from a65f06cfd789084b0d03ebcbd8a47235b5760f84. No level packages or local certification results are included. Keep Forest Camp Foundation as a control. The campaign map and dedicated capital sieges are outside this pass.

## Survey on Windows

Build SkaldEditor and Skald Win64 Development with UE 5.5.4. Verify the private Foundation package and the original Forest Camp before testing. Use the existing U03.2.1 reconstruction recipe only if the derived asset is absent and the source hash matches.

Run from the project root with $editor set to the full UnrealEditor.exe path.

```powershell
python -B -m unittest discover -s Scripts -p 'test_*.py'
python -B Scripts/battlefield_audit.py --editor "$editor"
```

The runner starts sequential editor game processes with explicit tabletop modes and NullRHI. It requests Skald.ValidateBattlefield and Quit through ExecCmds. The default list is Foundation, Ruins_01, two Tundras, two Deserts and Island. Check actual map routing and cook configuration for additional tactical packages. Use --maps followed by exact /Game/ paths for individual maps or local duplicates. A direct launch can encounter unloaded grids, redirects or uninitialized game state. Treat these as errors. Never substitute a different map or stale log. If needed, run the console command after deployment in an editor game launched with -SkaldMarchTerrain and pass its new host folder to the offline reader.

```powershell
python -B Scripts/battlefield_audit.py --surveys "$hostSurvey"
python -B Scripts/compare_battlefields.py "$hostSurvey" "$guestSurvey"
```

Use paired fresh captures from the same settled board for the second command. The new links column uses bit 4 + 3*dy + dx for each reversible step. Older surveys lack Board.txt and links and must be regenerated. Only diagnostic writes request full edge enumeration. Normal gameplay retains the original flood search. The authoritative network format is unchanged.

## Review before editing

Open Saved/Diagnostics/U0322/<run>/atlas.html locally. Use boards.json for per-group metrics and review.csv for coordinates. The latter lists each cut and a representative stand per nonpreferred region. Hover for the local trace actor and mesh. Those identify the surface under the anchor, not necessarily the cause of a blocked approach. Check the surrounding geometry.

- ERROR means missing or invalid evidence. Inspect the dedicated log. Exit 2.
- BLOCKED means no common preferred anchor or no preferred capacity on one half. Exit 1 unless an error occurred.
- REVIEW means a cut or nonpreferred stand warrants inspection. CONNECTED means neither was detected. Both return 0. Neither certifies combat.
- Separated counts the anchors outside the largest remaining piece of the affected region after removing one anchor. A narrow bridge can be intentional. The static graph excludes dynamic fighters and does not model every way a base can block neighbouring diagonals. Smaller-half capacity counts anchors, not simultaneous fighters.

Prioritize blocked deployments and high-impact cuts. Preserve each original and work in local duplicates. Record exact package names, source hashes, actor names, before/after transforms and tags in guarded recreation scripts. Keep all binaries local. Preserve tactical elevation, alternate flanks, difficult surfaces, cover and designated bridges. Test opposite directions and all 44 profiles again. Confirm playability with crowded cavalry, large bases, ranged and melee attackers, and production AI. Never relax movement, weapon or watchdog rules to pass an audit.

## Render and campaign gates

The local camera can cut away up to four consecutive SkaldCutaway props. It stops at an untagged blocker. Do not tag terrain, structures needed for tactical cover or gameplay walls. Check both target picking and hover behind layered props, orbit, change selection, deselect, withdraw and return. Confirm previously hidden actors remain hidden and other scenery returns. Weapon line of sight and terrain collision must remain unchanged. Inspect exposure, damage label collisions, zoom and input continuously on both peers before making specific visual adjustments.

Repeat both U03.2.1 natural campaigns on the final occupancy fix. Use normal 1600x900 and reversed 2560x1080 with 35 ms lag, 1% loss and 5 ms jitter. Compare survey pairs, withdrawals, survivor identities, artifact custody, populated Legend archive, cold restore and fresh reset. Repeat matched timing without verification or concurrent cooking. Preserve mismatch logs.

Freshly cook and stage with selected local duplicates on both peers. Use stock packaged executables without automation or gameplay flags, through Host and Join, deployment, movement, attack, result and campaign return. Record startup and quit-to-process-exit times separately and retain logs for delays. Headless surveys, direct map launch and harness combat cannot certify this gate. Report unexercised physical input and separate-machine checks explicitly.

## Source checks here

GCC C++17 with warnings as errors and undefined behavior sanitizer passed BattlefieldRegions and BattlefieldLinks. The latter compared every mask against independent enumeration on 1,000 randomized boards and checked the ordinary region labels. Seven Python tests passed, including 200 randomized comparisons against independent node removal, a 2,304-node chain, invalid data, profile coverage and a synthetic atlas. UE compilation, local maps, the batch launch sequence, visual behavior and stock packaged combat require Windows validation.
