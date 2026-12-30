# U03.2.5B | Continuous measured movement

**Development board only.** Stage A is local commit `ad5d5c9ea4ae29e2190465e436b986be826e4618`. [Stage A evidence](U03-2-5A-Validation.md) includes the corrected cover and terrain defaults. Stage B isolates a playable, networked two-action Movement 3 activation from the campaign. Ordinary battles still use integer anchors for their final destinations. Do not turn on continuous play in those battles yet.

## Run the pilot

From the repository root in PowerShell after building SkaldEditor Win64 Development, run

```powershell
& 'D:\UE5.5.4\Engine\Binaries\Win64\UnrealEditor.exe' "$PWD\Skald.uproject" '/Engine/Maps/Entry?game=/Script/Skald.FreeBattlefieldMode' -game -windowed -ResX=1600 -ResY=900 -SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions -SkaldFreeBattlefield
```

Hover over the sloped board. The active Axe & Shield miniature has a mint ring. Gold marks a legal landing, red marks a rejected location. Tick marks count whole inches along the route. The panel shows cost and remaining allowance **for this action**. Click a legal destination. Each accepted order spends one of two actions. Relaunch to repeat. This exercise does not load, write or import a saved match. The lab requires a Development build, the Entry game mode and matching flags. Current local optimized meshes are used where present.

For the repeatable two-peer test use

```powershell
python -B Scripts/check_free_battlefield.py --editor D:/UE5.5.4/Engine/Binaries/Win64/UnrealEditor-Cmd.exe
```

The launcher creates fresh user directories, waits for the actual IP driver on the chosen port, then connects the guest. It uses real DX12 offscreen rendering, a 1600x900 listen host and 2560x1080 guest, with -PktLag=35 -PktLoss=1 -PktJitter=5 on both. The probe supplies endpoints directly and uses the real pilot RPC. It exercises rendering, ownership and action validation, not physical mouse input, campaign combat or internet play.

## Geometry and authority

* FreeBattlefield.h shares PrintedCombat::Footprint (SkaldPrint namespace), MeasuredField sweeps and LivingRoute rectangle clipping with measured tactics. One printed mm = 4 Unreal units and one inch = 25.4 mm = 101.6 Unreal units. Movement 3 is 76.2 mm = 304.8 Unreal units. Distances and coordinates are doubles. The budget and stale-start tolerances are one millionth of a printed mm. Invalid, non-finite, effectively zero, oversized or off-board orders cannot spend AP.
* A route is the sum of horizontal base-centre displacements. There is no yaw term or diagonal multiplier. Each camera ray intersects the same inclined plane as the ground pose. The fixture has a continuous 6% grade. Rectangular unsupported areas use the same complete swept exclusion as walls. The printed footprint is a horizontal projection. Orientations are board-fixed. The pilot represents round and aligned oval bases in the current 44 profiles. It does not infer clearance from mesh bounds, or support arbitrary rotated convex hulls.
* Direct paths use no graph. Otherwise intersections of adjacent support lines around footprint-expanded obstacles form candidate turns. A* uses Euclidean remaining distance. Try 32, 64 and 128 directions as needed. Every leg must pass a fresh full-footprint test, including the final exact endpoint. No corner cutting, unswept shortcut or postvalidation smoothing. It can miss a near-tangent detour or a narrow composite passage. A negative answer from this bounded search is not a proof of geometric impossibility.
* FreeBattlefieldMode.cpp keeps a fixed shared geometry description and a server-created board GUID. The replicated game state has the owner, revision, action count, precise position and accepted trail. The server gets the caller from PlayerState, reconstructs the allowance from RUN-01, checks the start, board, owner and revision, re-plans, and updates the state exactly once. Only endpoints, starting position and tokens are submitted. A duplicate cannot spend an extra action. The revision is sufficient for this immutable board and single activation. Changing geometry or seat ownership in a real match must invalidate the revision. The pilot adds a network custom version in Skald.cpp and is gated off outside Development.
* The portable action gate rejects input during interruption. An authoritative stop distance can truncate an otherwise approved route inside a segment and consume one action. It is never a client field. The reaction handler itself still uses HedgeRoute and integer cells in live matches. The development board has no real reaction actors. No alteration to canonical combat, Legendary elevation, attack receipts, substepping or lobby flow.

## Migration ledger and safety gate

Reviewed before building the pilot. Paths below are relative to Source/Skald. The live battle still has a single cell-based occupancy contract. Never write a fractional location into the actor and leave a different CurrentCell behind.

| Area | Live dependency | Required conversion before cutover |
|---|---|---|
| Placement and travel | GridOverlayActor spawning, GridOverlayComponent WorldToGrid, GridToWorld, Register and dynamic footprint updates, FighterPawn BeginPlay, AlignToCurrentCell and OnRep_CurrentCell | Deploy exact board centres, validate support and reserve entire base. Make the spatial index return broad-phase candidates only. Remove client alignment and cell clamping. |
| Commands | Skald_PlayerController PickBattleCell, ServerExecuteTacticalCommand and ServerIssueTacticalCommand pass FIntPoint. GetBattleCommandHint uses PreviewMarch, LandingOutline and integer ticks. | Use cursor surface intersection, activation/revision and precise endpoint, preserve attack receipts and finish barriers. Render accepted polyline rather than independently smoothing through obstacles. |
| Locomotion | FighterPawn MoveToCell, PreviewMarch, GetMovementStepCost, visual path reconstruction, MarchField parent map, LivingRoute, MarchProbe and NetworkMatchDriver | Replace the marching cache and its cell keys with a versioned continuous query. Include geometry, occupancy, stance and reaction revisions. Current travel uses 3D steps and rounds ticks. Keep centimetres at the UE boundary only. |
| Combat and sight | ArtOfWar CenterOf, Separation, Resolve, RuneGap, SupportReach, InContact, RedirectSight, TerrainLane and silhouette samples | Use exact centres, actual eye heights, printed base support functions and world obstruction volumes for both preview and authority. Keep weapon/range, cover and Friendly Fire rules separate from Move expenditure. |
| Forced and exceptional motion | FighterPawn TryForceMoveToCell, pending HedgeRoute and TryPursuit, charges, Disengage, pendant, traps, swaps, area and displacement in Abilities/SkaldAbilityComponent | Sweep to first event, pause by action ID, settle the reaction, revalidate the remainder against changed actors. Add explicit passage grants only from authoritative effects. Re-test charge distances, contact and reaction ordering. |
| Withdrawal | GridBattleManager::TryWithdraw relies on AtBattleEdge and CanBreakAway. MeasuredField clamps centres to edges. | Check exact footprint contact against each board edge and continuous zones of engagement. Preserve whole-cost departure, site capacity, garrisons and custody. |
| AI and testing | Skald_AIController move, pursuit and support targeting, ArtOfWar::Approach, Tests/MarchProbe.h and route replays | Replace attack-anchor enumeration with reachable base-edge regions and the same continuous path tests. Update all overlays, diagnostics, route replays, deployment and save fixtures together. |
| Persistence | SkaldSaveGameLibrary rejects pending battles. Campaign warbands and battle results are not tactical positions. | Keep saves unchanged. Before supporting suspended tactics, version the surface, actor identities, centres, action token and outstanding reactions. Never round old anchors silently. |

### Parity ledger

**TT-13-0.B001**, Volume I line 557 in SKALD_CANONICAL_RULE_REGISTRY.json, allows a complete friendly pass on an ordinary Move. U03.2.5 deliberately overrides this in the free movement pilot. Both teams block the full sweep and endpoints. No implicit exception for facing, climbing or flight. Existing tactical matches continue to use printed friendly transit until migration is safe. The underlying registry has not been rewritten. Horizontal centre travel is a separate project instruction for Move only. It changes the old digital 3D cost on grades, without redefining weapon measurement, climbing or Legendary elevation.

## Validation evidence

Local outputs live under `Saved/Diagnostics/U0325` unless otherwise specified.

* **UE builds**. A missing lifetime macro parameter name failed the first editor compile. Fixed to OutLifetimeProps. Initialized the HUD goal to eliminate C4701. A stale makefile omitted FreeBattlefieldTest.cpp and the first standalone test selection returned zero with no report. Exclude BoardChampions. Forced source discovery with -gather -assemble, confirmed registration in GatherChampions/index.json, then repeated the suites. UHT and both targets used UE 5.5.4 bundled .NET 8.0.300 with UnrealBuildTool.dll, Win64 Development, -Project and -WaitMutex. XGE ran standalone with the existing license warning.
* **Portable and Python**. Portable contains 32 successful compiled MSVC programs including the original suites. Stops re-ran the changed FreeBattlefield.cpp after adding the interrupted detour. This covers 44 printed profiles x 360 integer bearings x three distances (2.37, 3 and 3.00001 in), narrow slots, tangency, a thin wall, unsupported gaps, full-width exclusion, both teams, invalid and stale orders and independent replanning after occupancy changes. Scripts discovery passed 46 and Tests passed 36, including three new evidence-reader tests. generate_four_armies, generate_weapon_profiles and generate_champions --check succeeded.
* **Existing campaign**. `Saved/Diagnostics/NetworkMatch-hp8hf9w0` used `python -B Scripts/test_network_match.py --tabletop --four-armies --art-of-war --champions --observe-sync --dice-fairness --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 360`. Stage A network smoke passed including tactical attack, battle return, dice agreement, report closure, strategic resumption and public-state agreement. Surface CRC 279bc041 matched after the guest replaced 2,225 Z samples. This driver is distinct from the AI cover world. An AI shooting specifically at a remote human under cover remains a live verification case.
* **Dice**. CadenceChampions/index.json and cadence.txt record Skald.Dice.PhysicalCadence with -SkaldDiceFairness -SkaldDiceSamples=64 -SkaldIndependentSeed=325. At 60/30/24/20/15/10 Hz, 64 of 64 physical completions each with 2/1/2/0/0/1 retries respectively. No numeric recovery. 384 distinct launch seeds, 1,056 faces. This is a reliability check and not proof of statistical fairness.
* **Rendered and replicated**. March-_stcz8ar exposed the default Entry mesh under the landing marker. The corrected stage lifts the test board above that geometry, aligns the long model axis, and uses a fixed camera exposure. In March-n4o84h40, Host.png and Guest.png show gold landing and two marks, Host1.png and Guest1.png show the detour, and Host2.png and Guest2.png show the resting position and exhausted AP. Both log the same GUID, starting centre (-35,-40) mm, then (1.1188,8.1584) at 1 AP and (1.1188,-52) at 0 AP. Guest preview and server cost agreed at 60.198 mm (2.37 inches, two points) and 65.863515255 mm (2.59 inches displayed, eight points). Duplicate and observer both rejected. These captures are a simple movement study, without the final artistic pass.

### Final rerun

VerifiedDefault, VerifiedMeasured and VerifiedChampions contain the exported Unreal reports after the stop-distance test was added. Treat warnings separately from failure. The engine reports success even on the AICover early return outside Champions. The effective counts below explicitly exclude that no-op.

| Group | Clean reported | Reported with warnings | Gated out of reported total | Executed successes | Failed |
|---|---:|---:|---:|---:|---:|
| Default Skald | 74 | 32 | 1 | 105 | 0 |
| Measured Skald.FourArmies | 10 | 1 | 1 | 10 | 0 |
| Champions Skald.FourArmies | 8 | 3 | 0 | 11 | 0 |

These are overlapping selections. PrintedCombat, ChampionFramework and AICover produce warning output, including attack presentation logging. Keep the original logs. VerifiedBP compiled 19 in memory with no packages saved. Both Win64 Development builds returned 0. The final test pair `March-w4dpol__` passed the strengthened host/guest report checks and produced three screenshots per participant. Two clean exits. The HUD supports a manually chosen point via mouse deprojection. Interactive desktop clicks, production battlefield placement, remote AI cover with an actual human, real combat interrupts at fractional positions and cold save relaunch were not certified in this pilot. Legacy campaign automation and the existing save regression tests remain separate evidence.

### Cost and limitations

Local Timing.cpp and QueryClock/Timing.txt used MSVC /O2 with Unreal and linking stopped. Five obstacles, 100 warmups then 1,000 calls per case, small endpoint perturbations, wall-clock query timing in microseconds.

| Query | Median | p95 |
|---|---:|---:|
| Direct | 0.2 | 0.3 |
| Post detour | 18.5 | 29.3 |
| Same obstruction, insufficient detour budget | 85.6 | 86.8 |

The development HUD currently evaluates one hovered point per frame. Detours can compare quadratically many candidate pairs and sweep against every obstacle. These measurements exclude rendering, input latency and large combat populations. Before a broad rollout, index nearby shapes and profile populated terrain. Cache only against complete geometry, occupancy and activation revisions.

**Recommended next step**. Build a world-surface adapter on a disposable Forest Camp variant. Validate continuous swept support across transitions, real collision meshes, cliff lips, ramps, uneven terrain and gaps. Model no-support regions explicitly. The current pilot has one analytical plane and aligned wall volumes, with no Chaos sampling of authored battlefields. Render meshes are illustrative and collision uses the defined printed bodies and volumes. Next migrate engagement, movement reactions, exact occupancy, AI and combat sight together, then repeat the paired movement test in a normal deployment through withdrawal and campaign return. Keep the pilot isolated until the ledger is clear.
