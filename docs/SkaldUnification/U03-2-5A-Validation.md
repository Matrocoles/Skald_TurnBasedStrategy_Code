# U03.2.5A | Cover, authored terrain and the base grid

Local branch `codex/skald-u0325-free-battlefield-foundation`. Recovery point `6ca63caf764c047c5bb9fcc00a6d498f88e01702`. No original map, Blueprint, physics setting, save schema or campaign rule was edited.

## Why a ranged AI could stop

On the authority, ASkaldAIController::ProcessQueuedActivationIntent issued the attack and used AP expenditure as proof that completion was still pending. AFighterPawn::ResumeDeclaration selects the actual target (including Friendly Fire), then checks sight and Cover. A blocked shot starts an empty outcome list. Damage playback and ClearQueuedAttackState(true) can broadcast OnQueuedAttackFinalized **before** TryAttackNearestEnemy returns. The listener was bound, but its wait flag was false. The caller subsequently armed a wait for a second notification that would never come. This is independent of physics settlement or the owner's request receipt.

After the call, the AI rechecks the current fighter and live queue. A completed action takes the existing continue or finish path. GridBattleManager still owns presentation drainage. A matching physical roll arriving after target loss now clears the queue and signals completion instead of dropping the target reference alone. Manual roll triggering checks for lost targets before starting a roll. No new timer, cover threshold, AP refund or forced phase advance.

## Evidence

* Local evidence under `Saved/Diagnostics/U0325`. RedChampions reproduced stale waits for blocked shots with one and two AP and zero completion for a destroyed target. The first harness also had the attacker marked human in the battle payload, so its ordinary final-action assertions were not reliable. The final fixture sets the AI flag. ReviewChampions exercised the redirected ally. StageAChampions added the AI's next scheduled intent and a second same-side archer. The fixture uses a transient authority world, seeded Veil checks and supplied physical callback faces. It includes misses, critical hits, lethal damage, invalidation and duplicate delivery. No remote human connection is simulated by the fixture.
* The pre-change Arena camera studies are Baseline1600x900 and Baseline2560x1080. Compare the same After.png in PostA1600x900 and PostA2560x1080. The names within each folder refer to the camera grade. The revised captures show the same standing figures and wooden structures, without the persistent patterned overlay. They predate the subsequent obstacle opt-in. These are direct editor-game DX12 offscreen views.
* Runtime base instances and base decals are cleared even if a serialized Blueprint asks to draw them. Editor preview still honors bDrawBaseGrid. Development games can launch with `-SkaldShowGrid`. Temporary deployment, targeting and movement indicators remain separate.

## Terrain

Sampling a world-static surface used to assign the rough flag in Automatic mode. That same flag also provided support in vertical traversal. Support now has its own surface-frame bit (64), independent of Rough (8). Both are replicated. Use matching peers, Art of War network version 5. Explicit SetCellDifficult, WholeGrid and the new Explicit obstacle footprints mode remain available. In that mode bAddsDifficultTerrain opts individual obstacles in. Legacy Automatic and Disabled never infer penalties from surfaces or legacy prop bounds. Blocking, opacity, climb and scenery are independent.

The first private survey (`Saved/Diagnostics/U0322/302433b2a5734ec48a0fc04bb98043cb`) found all eight grids already serialized as Disabled. After removing automatic classification the *final* obstacle masks still included penalties, even on every Desert II cell. The opt-in fixes that second source without touching map files. Reproduce with `python -B Scripts/battlefield_audit.py --editor D:/UE5.5.4/Engine/Binaries/Win64/UnrealEditor-Cmd.exe --layouts --crowd`. Read CanonicalSurface.csv after registration. InitialPenalty alone is insufficient.

The repeat survey is in `Saved/Diagnostics/U0322/8a65289b26324c399d4f957dbb07b877` (the audit tool uses U0322). Across 18,048 records, all coordinates, heights, blocking, scenery and opaque masks matched. Only 3,378 rough bits changed. These are intermediate versus final observations, not a stock comparison of the earlier automatic mode.

| Map | First rough | Final rough | Final contact / route / wait |
|---|---:|---:|---|
| Forest Camp Foundation | 285 | 0 | 0 / 16 / 0 |
| Ruins | 10 | 0 | 3 / 13 / 0 |
| Tundra I | 318 | 0 | 3 / 13 / 0 |
| Tundra II | 137 | 0 | 3 / 13 / 0 |
| Desert I | 125 | 0 | 4 / 12 / 0 |
| Desert II | 2304 | 0 | 2 / 14 / 0 |
| Island | 98 | 0 | 4 / 12 / 0 |
| Arena | 101 | 0 | 4 / 12 / 0 |

Both AI probes started on every map, without MarchMismatch or ApproachMismatch. Desert II previously had three waiting fighters in this snapshot. These are opening routes, not combat certification. The audit retains REVIEW for map topology.

SkaldEditor Win64 Development with UHT passed (SkaldEditor-Mask.txt, XGE license warning). MaskChampions/index.json contains 7 clean and 3 warning successes, 0 failures, 0 not run. AuthoredGround checks legacy Automatic, explicit overrides, blocking and host frame adoption. APort3/BattlefieldFoundation.txt passed the portable surface regression including rejection of reserved bits. Python discovery passed 43 in Scripts and 36 in Tests. All three catalog --check commands returned zero. Full cross-mode and network results follow with the foundation report.
