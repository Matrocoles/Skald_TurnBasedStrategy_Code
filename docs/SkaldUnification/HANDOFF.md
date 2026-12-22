# SKALD development handoff

Updated 22 December 2026. Start here when resuming development in ChatGPT or Codex.

## Latest U02.6 illustrated Fate integration

The supplied `FateAtlas.png` is now installed locally under `Content/SkaldHUD/`, SHA-256 verified exactly against the approved document, and locally Git-excluded. All 30 canonical illustrations and 120 coordinate bounds passed. Refined square art to 220 logical pixels with a muted gold mount and pixel-accurate inset, retained text fallback for missing/invalid art. Final editor and game Development builds passed and all 89 Unreal tests passed. Normal illustrated 1600x900 and reversed/emulated 2560x1080 host/client campaigns passed with reveal, history navigation, and correctly cropped art (including long reference-only FATE-25). Missing-file fallback passed on both peers and exact source file restored. Actual UAT stage passed and extracting the PNG from the compressed pak returned its identical SHA-256; existing cooked data was reused, so fresh cook/packaged runtime testing remains open. See [illustrated validation](U02-6-Illustrated-Validation.md) for mapping and text evidence. Binary artwork, screenshots and staged build remain local. No gameplay rules changed.

## Previous U02.6 The Fates of Skald integration

The new `codex/skald-u026-fates-integrated` development branch is based on validated U02.5.1 `57285eff95d6eccdcb802cadf11aad5480e2c892` and incoming `cd3a3e5e4c97718bef500826eb3808f9a265a33d`. See [Fate scope](U02-6-Fates.md) and [U02.6 validation report](U02-6-Validation.md). UE 5.5.4 UHT and native editor builds passed, 89 Unreal tests, ten portable C++ suites, 17 Python tests and 19 Blueprint compilations passed. Normal and reversed rendered campaign runs at both resolutions verified the quiet first round, shared round-two events (Harvest/Famine/Call to Arms), income, native reveal/history, maritime and Engineering UI. Audio-enabled Call to Arms verified reveal audio component startup. Corrected a native TObjectPtr compile error, Fate seal/activity-feed overlap, historical status and suppressed-artifact panel action/bonus text. Expanded authority tests cover extra actions, Tempest/Safe Passage, Guilds, Uprising, revolt modifiers, human/AI Amnesty, Discovery/Ransom, grid modifiers and save integrity. Reversed/emulated natural Curse of Kings revolt and populated neutral conquest passed with 44 matching dice rolls, both returns retaining a single Fate and identical artifact custody. Final reversed/emulated ultrawide rendered retry also completed both battles with 53 matching rolls and confirmed corrected suppressed-artifact labels on both seats. Actual standalone postbattle save/relaunch and same-process menu return/fresh match passed. The eight reference-only cards and exact tabletop tactical scope remain open. The supplied Fate artwork ZIP is absent from Downloads; text-only interface is validated and the actual file/hash/UV verification remains pending. No binary assets or screenshots are included in publication. See the validation report for specific scenario evidence and remaining manual checks.

## Latest U02.5.1 Printed Atlas integration

Branch `codex/skald-u0251-atlas-integrated` based on validated `8a1f31b75004ab5fd0a1efbe19effb2c8a2e551f`, with incoming `39ce78f55600b8eac9b7eb36d6511a41fe4494a7` integrated as `333cb2fa`. See [atlas scope](U02-5-Atlas.md) and [U02.5.1 validation](U02-5-1-Validation.md). The sole OverviewHUD merge conflict retains the validated maritime CanOrder, CanAuto, CanChart and VoyageToggle behavior. UE 5.5.4 Win64 Development Editor build passed, 85 Unreal fixtures, nine portable C++ suites, 17 Python tests and 19 Blueprint compilations passed. Both rendered host/client resolutions passed, including reversed initiative at 35ms lag, 1% loss and 5ms jitter. All 42 actual anchors, six capitals and 84 routes verified against the actual Plane UV frame, maximum projection error 0.5 units; both battle-return checks, manual deployment, Auto Deploy, two campaign rounds, Voyages and baggage passed. Standalone postbattle save/relaunch and actual same-process menu return/fresh match passed with normal exits. Corrected printed camera zoom, advisory foreign inspection and stale local/remote deselection. The specific OverviewMap Plane uses the local `SkaldAtlas` tag; its binary and the atlas texture stay local. The 44 final screenshots and original diagnostics remain under Saved. Physical RMB and mouse wheel, clean cooked/package and separate-machine verification are outstanding; the previous intermittent lobby travel stall did not reproduce. See the validation report for exact test boundaries and remaining presentation observations.

## Latest U02.5 validation on codex/skald-u025-maritime

See [Voyages and Auto Deploy](U02-5-Maritime.md) and [U02.5 validation](U02-5-Validation.md). Integrated incoming `2f975f57e3ceb3ee472fbca87cc6bf7aef0f88de` over U02.4.1 `befe2cab90cce050d54a7ac920aeee2e3ea2243c`. Local UE 5.5.4 UHT and editor builds succeeded. All 85 Unreal tests, eight portable C++ suites, 17 Python tests and 17 Blueprint compilations passed. Normal/reversed Auto Deploy, manual placement, campaign reinforcements, Engineering, artifacts, controlled revolts and two natural combat regressions passed. The controlled sea-conquest scenario selected the existing island Harbour map, completed both battles with 55 matching rolls, captured the relic and ten surviving troops, and retained the stationary boat at origin. Actual standalone departure, at-sea restoration, next-opening D10 attrition and post-attrition restoration passed in four independent processes. The first post-conquest resave exposed a roster-order versus stable-ID defect during AI restoration; the fix passed the previously failing save/relaunch and the full regression suite. Rendered overview workflows at both requested resolutions passed with actual Auto Deploy, Voyages, War Council and baggage widget interactions. The navy chart now remains open during HUD refresh and shows phase and capacity requirements. No binary content was published.

Final normal and reversed/emulated smoke and manual campaign checks passed after the roster fix, as did a repeated fleet save/relaunch. One emulated lobby travel attempt stalled before MatchIdentity and the retry passed. Remaining discrepancies include multiple ocean fleets, player-selected cargo jettison, independent attack baggage, intermediate cargo pickup/drop, whole-fighter tactical sea withdrawals and failed ocean landing return voyages. A dedicated Harbour board, Fates, named Legends, full live AI fleet strategy, physical D10, same-process fresh-match restart and cross-machine/packaged certification remain open. Read the validation report for controlled-fixture boundaries and evidence.

## Current development status

SKALD: The Conquest of Realms is a medieval fantasy territorial strategy game with tactical battles and server-authoritative physical dice. The approved goal is one tabletop ruleset with a digital implementation in Unreal Engine 5.5.4. The current local UE 5.5.4 editor build succeeds. U02.5 adds maritime routes, capacity and fleet persistence, Auto Deploy and the Voyages chart. U02.4.1 adds tactical artifact carrier planning, active/passive custody, artifact effects, drop and pickup, and campaign reconciliation. Both rendered natural revolt and artifact conquest scenarios, both Engineering transport scenarios, previous artifacts/Engineering/campaign regressions, and standalone postbattle save/relaunch passed. Full rules parity and complete-match certification remain open.

### Repository and provenance

- Repository: Matrocoles/Skald_TurnBasedStrategy_Code.
- Current development branch: `codex/skald-u026-fates-integrated`, integrated upstream `cd3a3e5e4c97718bef500826eb3808f9a265a33d`. Previous atlas branch: `codex/skald-u0251-atlas-integrated` at `57285eff95d6eccdcb802cadf11aad5480e2c892`. Previous maritime branch: `codex/skald-u025-maritime` at `8a1f31b75004ab5fd0a1efbe19effb2c8a2e551f`.
- Previous development branch: `codex/skald-u0241-tactical-artifacts`, integrated upstream `ce1ccfe2edcbb88c95a756d04d57a651cec6b56a`, directly based on the validated U02.4 `db8aefc063ed63ef4609eef969cff0807eaab1cf`.
- Historical U02.4 development branch: `codex/skald-u024-artifacts`, integrated upstream `c55088bfa9585ee32e0ff1e64156fa41dc4871d1`, directly based on the validated U02.3 `18be3bc9d33be1e945fd0fea095aa575817c7528`.
- Prior U02.3 development branch: codex/skald-u023-engineering, integrated upstream 8bc82b249a0ba794cd7515139d94d3e2161552d5, based on tested a7868d8cde0fd8c27ab0eca45339e4eb3cec58df. Prior branch: codex/skald-u0221-campaign-continuity, integrated upstream 7113b368db25a84eb8d700c477318f037b321668, based on tested 1abb1f56ed19555c8602a2436b9d5d740cadf84e. Previous branch: codex/skald-u022-revolts-neutrals, integrated upstream 78b6417c1a0c7c651ec869f63d74ff770e97a8ba. Earlier branch: codex/skald-u021-campaign-turns. U02.1 upstream source: ca7f242139a9ca478266b6ee3242a56421abe1b2, based on validated U02 commit 81cb0fe3e3a68ac52325343436aac8e39096841d. The preceding integrated checkpoint remains codex/skald-unification-integrated at 5756c9482397fc627a69f8456b98cc54b78f7b9c. The earlier documentation-only branch remains codex/skald-compact-battle-hud.
- Historical compact HUD source baseline: 0319b5514383ba017b24f2d17e117566b4cd33bb.
- Earlier integrated upstream source: origin/codex/skald-tabletop-unification at bad5e5f7b352f8eaeeb9a3fc68e88e0356295ff4, applied over the previous initiative-and-tactics changes (fcb5472).
- Earlier integrations, in order: HUD readability (025fa6f6), battle selection/camera (1d484747), overview controls (f4cc269b), overview polish/reset (ea83a771), dice camera/results (a5507ce0), command UI (79669cff), battle feedback (f238e134), dice settings (31cc74b), initiative/tactics (fcb5472).
- Publication update: the integrated branch includes the locally tested C++ source, automation fixtures, Scripts/test_network_match.py, Tests/TotalWarOpening.cpp, Config/DefaultGame.ini and Skald.uproject. The earlier documentation-only commit is 12d43e6fc89164e7bfcf1c355fa4f2d20ed87e90. Local content changes, personal editor profile changes, the Python bytecode cache, generated files and other local audit material remain outside this source commit. The earlier successful build and tests used the local content and engine; a clean remote checkout has not been compiled or runtime certified. The new cook-map entries for ForestMaps/Skald_BM_Forest_Camp_01, Ruins/Ruins_01, DesertMaps/DesertMap_02, L_PersistentRoot and L_DiceBoard refer to locally present assets that are not included in this source publication.
- The existing local stash and developer changes are preserved. The pre-publication file-level source/configuration inventory is [included here](Diagnostics/LocalSourceAndConfigInventory.txt). This publication snapshots existing source changes; it does not migrate additional gameplay rules or binary assets.

## Latest U02.4.1 compilation and test evidence

See [tactical artifact scope](U02-4-1-TacticalArtifacts.md) and [U02.4.1 validation](U02-4-1-Validation.md). UHT and the local UE 5.5.4 editor build passed. All 83 Unreal tests, seven portable C++ suites and 17 Python tests passed. The two tactical artifact tests exercise carrier usage persistence, fresh engagement reset, AI nearby pickup, actual two-enemy Disengage, Boots and Elven Agility, Pendant movement, all base modifiers, Dominion, Gauntlet reroll and per-hit/total defenses. Corrected attack snapshot accounting, one-shot battle restoration retry, transient replication observation, stale planning round labels, clipped HUD buttons and suggested carrier camera focus. A normal rendered match completed the capital revolt and the populated neutral conquest with 44 matching physical rolls and matching Pendant custody. The native standalone save and relaunch after that verified battle passed with two normal exits. Both Engineering artifact transport scenarios, previous artifact search/Engineering/campaign and original natural revolt/neutral conquest regressions passed. The first reversed rendered battle completed the capital battle and entered artifact planning but triggered a false watchdog during initiative completion. The final reversed ultrawide retry passed with 47 matching physical rolls across two legitimate battles under 35 ms lag, 1% loss and 5 ms jitter. Seventeen affected Blueprints compiled in memory without errors or warnings. The final ultrawide screenshots confirm the corrected native HUD and camera. Immediate artifact-free battle cleanup was tested in a fixture; a third consecutive live artifact-free battle and final standard-resolution visual recheck remain open. See the validation report for precise runtime evidence. Keep named carrier persistence, complete tabletop action/reaction pipeline, all effects in full live AI combat, distant pickup planning, siege transitions, Fate interactions and packaged/separate-machine certification open.

## Historical U02.4 compilation and test evidence

See [Artifacts and Reliquary scope](U02-4-Artifacts.md) and [U02.4 validation](U02-4-Validation.md). UHT and the UE 5.5.4 editor build passed after a C4456 shadowing correction. All 81 Unreal tests, six portable C++ suites, 15 Python tests and 17 in-memory Blueprint compilations passed. Default and reversed two-seat artifact searches passed, including 35 ms lag, 1% loss and 5 ms jitter. Actual widget searches and synchronized final inventories passed in both 1600×900 and 2560×1080 offscreen sessions. Controlled standalone baggage delivery, disk save, process quit, load/relaunch and capital offering passed at both resolutions, with six normal exits and full board and lock checks. Capital surrender remains a later-opening decision and produces a local award before normal reinforcement; retirement is permanent. The final UI clarifies equipment escorts, artifact counts and search/reroll wording. Conquest and neutral conversion preserve artifact custody and retirement while resetting the search allowance. The natural capital revolt and populated neutral conquest rerun passed with 61 matching dice rolls. Keep live multiplayer delivery/capture/offering, natural AI artifact turns, physical mouse and packaged separate-machine tests open. Tactical artifacts, named carriers, Fate interactions and other remaining tabletop discrepancies remain future work.

## Historical U02.3 compilation and test evidence

See [Engineering scope](U02-3-Engineering.md) and [U02.3 validation](U02-3-Validation.md). UHT and the UE 5.5.4 Win64 Development Editor build passed. All 79 Unreal tests, five portable C++ suites and 13 Python tests passed. The original two-round campaign and natural capital revolt/neutral conquest regressions also passed. The original normal Engineering scenario and both rendered seats at 1600×900 and 2560×1080 passed, with reversed initiative and 35 ms lag, 1% loss and 5 ms jitter at ultrawide. War Council and baggage use actual widget handlers, including navigation, cancellation and confirmation. The local UI fixes improve feedback, modal map-click handling, inventory counts and stock labels. Authority fixtures cover all construction commands, conversions, shared action budget, capital assault requirements and ladder transfer through a controlled battle return. The existing AI fixture verifies actual ladder construction, gate prioritization and turn completion; save schema 3 round trips equipment and cargo locks. Fifteen affected Blueprints compiled in memory. Screenshots and large local assets remain local. Tactical siege equipment simulation, maritime capacity, intermediate equipment pickup/drop, standalone save relaunch, natural AI combat, packaged, physical mouse and separate-machine validation remain pending. See the validation report for exact results and reproduction commands.

## Latest U02.2.1 compilation and test evidence

See [U02.2.1 scope](U02-2-1.md) and [U02.2.1 validation](U02-2-1-Validation.md). The UE 5.5.4 editor build passed and all 76 Unreal fixtures passed, including the original 74, casualty activation handoff and last-capital versus last-territory elimination. Four portable C++ suites, ten Python tests and in-memory compilation of 15 relevant Blueprints passed. Corrected a production battle stall when a dead non-active fighter changed ownership of the still-active fighter's turn, and corrected fixture seeding before income deployment. Natural capital defense followed by populated neutral conquest completed in one two-seat match, both with default choices and reversed/emulated choices. The first emulated run had a transient phase comparison failure; its raw logs passed corrected settled-state verification. The final repeated emulated natural scenario passed all six checkpoints in 629.79 seconds with 38 matching rolls, two lost garrison points, eight survivors and legitimate neutral conquest. Both controlled smoke scenarios passed and verify actual partial capital withdrawal through ordinary RPCs with four regular points evacuated, ten garrison points remaining and seven original rebels. See the validation report and diagnostic directory for actual results. The retained local assets were used. Continue with live single-player mid-revolt save/relaunch and AI-commanded natural combat, then the canonical unification roadmap. Persistent named roster assignments, tactical withdrawal, dedicated battlefield geometry, packaged/cross-machine and full-match certification remain open.

## Latest U02.2 compilation and test evidence

See [U02.2 scope](U02-2.md) and [U02.2 validation](U02-2-Validation.md). Build succeeded against UE 5.5.4 and all 74 Unreal fixtures passed, including four revolt tests. Both default and reversed/emulated two-seat controlled revolt runs passed. The emulated two-round campaign regression and 15-checkpoint tactical return smoke also passed. Ten campaign and HUD Blueprints compiled in memory with zero errors or warnings. Fixed duplicate/stale territory cache entries after streamed battle return (84 before, 42 after), synchronized reconciliation and clarified neutral result notices. All 12 existing factions passed exact-cost roster selection for budgets 1–120. Existing battlefield maps are configured as transitional overrides. The save fixture tests a pending faction selection and subsequent opening; the AI fixture tests capital revolt preparation. Natural conquest, live AI battle completion, populated neutral battle completion, canonical terrain/garrison geometry and packaged/separate-machine testing remain open. See the validation report for the precise evidence and reproduction commands. Continue with the remaining U02.2 playtest scenarios, then the approved unification roadmap.

## Latest U02.1 compilation and test evidence

See [U02.1 scope](U02-1.md) and [U02.1 validation](U02-1-Validation.md). The latest increment establishes the per-seat round counter and three-action end phase. Fortification is its only implemented action. Incoming troops are locked for the phase; original mobile troops can still move. End Turn is a distinct command. The production AI handles the new phase, and campaign action history is persisted.

- Final SkaldEditor Win64 Development build passed (seven actions, 16.41 seconds). All 70 Unreal tests passed, including SaveRoundTrip, RestoreAndContinue and AICompletion. Six Python and all three portable C++ checks passed.
- Two live, two-round tabletop scenarios passed with both initiative choice policies. The reversed test used DX12 offscreen, 35 ms latency, 1% packet loss and 5 ms jitter. Both peers verified turn order, exact grants, total armies (134 each), three actions, invalid and out-of-turn requests, disconnected routes, locked arrivals and rejected fourth move. Round two ended with zero spent actions for both.
- Emulated battle-return smoke passed all 15 checkpoints, including correct EndActions resumption, synchronized dice and public state. This controlled smoke does not certify natural conquest.
- The actual local HUD captures show the correct round, active player, three-action budget and controls. Ten relevant Blueprints compiled in memory without errors or warnings. The redundant host debug phase text was removed while phase logging remains.
- The save restore fixture writes and deletes a unique slot and continues the third allowable action; the AI fixture exercises production AI handoff in an authority world. Live human/AI, packaged, separate-machine and manual rendered input validation remain outstanding.
- Engineering and Artifact Search are pending in the mixed action phase. Future opening steps have no effects yet. Full parity and natural match certification remain outstanding.

See [U02.1 diagnostic evidence](Diagnostics/README.md).

## Historical U02 compilation and test evidence

See [U02 validation](U02-Validation.md) and [U02 review](U02-Review.md). The source branch adds versioned per-seat campaign state, first-turn base seven replacing the legacy grant, later floor-based base plus complete-realm bonuses, capital-only reinforcement with garrison deficit priority, two distinct first-turn attack targets, and the expanded network driver. Legacy version-zero saves retain their prior behavior.

- SkaldEditor Win64 Development compiled successfully on the first attempt, 21 actions, 108.06 seconds total, with no compilation errors.
- 67 Unreal tests passed (44 clean, 23 with warnings), zero failures or skips. Six Python tests and both portable C++ fixtures passed.
- Four live tabletop listen-server/client runs passed: default placement, reversed placement with 35 ms lag/1% loss/5 ms jitter, tactical return without emulation and tactical return under the same emulation. Both placement runs passed four checkpoints, both battle runs passed all 15. Each opening verified 28 batches and authoritative 120 points/30 garrison per side. Both battle runs confirmed matching dice and settled public state. The smoke driver ends tactical battle after two attack presentations, so natural conquest remains uncertified.
- No new production gameplay defect was reproduced during these scenarios. No source changes were needed to pass.
- Current reports, trace excerpts and individual test results are indexed in [Diagnostics](Diagnostics/README.md). Human/AI, rendered widgets, packaged and separate-machine tests remain outstanding.

## Historical pre-U02 compilation and test evidence

| Item | Actual result |
|---|---|
| SkaldEditor Win64 Development, UE 5.5.4 | Successful rebuild, exit code 0, 29 actions, 44.46 seconds total. VS 2022 MSVC 14.38.33145 and Windows SDK 10.0.22621.0. |
| Initial unification integration build | Failed with C2065 for StartingResources in TotalWarSetup.cpp. Corrected by moving the existing constant into shared GameMode scope. |
| Build warning | XGE coordinator license unavailable, build completed in standalone mode. |
| Latest Unreal rules regression, NetworkMatch-tjp5gyfb | 67 passed (44 clean, 23 with warnings), zero failed, skipped or in progress. Same-machine headless Development Editor; no network processes launched in rules-only mode. |
| Portable Tests/TotalWarOpening.cpp | Compiled with MSVC C++17 and executed successfully. Atlas check, 36 die-roll combinations and 1,000 modeled openings passed. Models do not exercise Unreal actors, replication or the HUD. |
| Prior initiative/tactics network smoke, NetworkMatch-rtvegvzo | Passed on same-machine DX12 offscreen Development Editor with 35 ms lag, 1% loss and 5 ms jitter. Lobby, territory IDs, placement, tactical attack, dice agreement, battle return, result display/close, turn resumption and public state agreement all passed. Used the legacy 43-territory opening before the latest unification integration. |
| Packaged build on latest unification source | Not executed. Earlier milestone 02.6 DX12 offscreen lobby/quit cycles passed on retry. |
| New canonical opening, rendered UI and network | Pending actual runtime validation with human/AI and two human participants. |

Evidence: [rebuild excerpt](Diagnostics/TabletopUnification_Rebuild-excerpt.txt), [initial compiler errors](Diagnostics/TabletopUnification_Build-excerpt.txt), [latest rules report](Diagnostics/NetworkMatch-tjp5gyfb-Report.json), [individual test results](Diagnostics/NetworkMatch-tjp5gyfb-AutomationTests.json), [prior network report](Diagnostics/NetworkMatch-rtvegvzo-Report.json). The original local diagnostic archives retain full logs and test artifacts.

Reproduction from a local Windows installation with UE 5.5.4:

- Compile using the engine's bundled UnrealBuildTool: SkaldEditor Win64 Development, project Skald.uproject.
- Run python Scripts/test_network_match.py --engine-root D:/UE5.5.4 --rules-only --timeout 180.
- Build and execute Tests/TotalWarOpening.cpp using a C++17 compiler, with assertions enabled.
- For packaged testing, use the previously verified DX12 offscreen path: /Game/Blueprints/Maps/Skald_Lobby -d3d12 -RenderOffscreen -nosound -unattended -nosplash. The engine NullRHI shutdown issue remains a separate limitation.

## Canonical tabletop baseline and audit maturity

The active baseline is v2.4, consolidated amendments through #105, Map Revision 02, 18 December 2026. All four original source documents were located locally. The developer visually confirmed the map. See [source register](SKALD_CANONICAL_SOURCE_REGISTER.md) for exact names, hashes and governing authority. Volume I governs battle, Volume II governs campaign (section 15 governs connectivity), Volume III governs factions and fighters. Historical amendments provide provenance.

U00 remains an interim audit. Its documented extraction checkpoint records 184 stable heading occurrences, 1,812 candidate source blocks, 17 manually reviewed atomic rules and 16 populated reference datasets. Existing classifications at that checkpoint were 4 exact, 5 partial, 5 conflicting and 3 unverified. These counts predate the new Total War implementation and should be revalidated, rather than presented as current parity metrics. Structural data checks covered 42 territories, 6 capitals, 6 realms, 84 connections, 4 factions, 44 fighter types, 30 Fates, 10 artifacts and 7 feats. All 176 printed fighter core-stat comparisons matched, and 52 weapon profiles were normalized. Review of governing exceptions and interactions is incomplete.

## Implemented tabletop rules in the local integration

See [upstream implementation notes](../TabletopUnification.md). Key code is Source/Skald/TotalWarRules.h, TotalWarSetup.cpp, Skald_GameMode.cpp, Skald_TurnManager.cpp, Skald_PlayerController.cpp, Territory.cpp and UI/OpeningChoiceWidget.cpp.

- Fresh two-player Total War mode defaults on (bUseTabletopDuel). Larger matches and legacy saves retain their previous opening.
- Deal exactly 21 territories and 3 capitals to each player from the printed atlas. Allocate one regular point to every holding and 69 reserve points per player.
- Independent deployment D6 contest with tie rerolls, then the winner chooses the first deployer. Alternating batches of one to five points until each reserve is exhausted, with ordinary server validation of ownership, priority and budget.
- Add ten capital garrison points per starting capital once. The intended opening allocation is 90 regular and 30 garrison per player. Protected capital points cannot move or commit as ordinary troops. This is aggregate-point protection, with later canonical garrison and persistent-roster rules still pending.
- Independent campaign D6 contest with tie rerolls, then the winner chooses who takes the first campaign turn.
- Canonical atlas defines 42 territories and 84 named typed routes. Land, bridge and ordinary sea links are used as immediate adjacency at this stage. The great-ocean link is unavailable for immediate travel pending delayed-voyage mechanics.
- Atlas-specific state is retained via bAtlasRules in snapshots and save data. Stable completed-opening single-player overworld saves are supported in code. Mid-opening saves and reconnection are unsupported, and an interrupted setup requires restart.
- Existing campaign reinforcement, resource, battle, faction and victory systems continue after setup. Their complete canonical migration is pending.

These are implemented code paths and portable model results. The U02 tests now certify headless two-seat opening and tactical return, with further manual/negative-case validation pending.

## Territory data validation

The actual Unreal asset /Game/DataTables/TerritoriesDataTable exported 43 rows. The printed atlas requires 42. All 42 canonical names map uniquely after aliases and punctuation normalization, and all 42 capital flags match. The new source atlas exactly matches all 84 typed routes in the U00 extracted datasets.

| Comparison | Count |
|---|---:|
| Legacy-only extra territory | 1 (Spring Isle, ID 16) |
| Legacy valid undirected links | 100 |
| Matching canonical links | 71 |
| Missing canonical links | 13 |
| Extra legacy links | 29 |
| Asymmetric directed links | 12 |
| Invalid references | 2 (ID 0) |

Legacy Erif and Frayton realm assignments differ from the atlas. Spelling aliases include Sugiria/Sugira, Vulkrum/Volkrum, Omenwhick/Omenwick, Volkridge/Volcridge, HazelHallow/Hazel Hollow, HowlingViel/Howling Veil, Timber Rock/Timberock and Armens Grasp/Armen's Grasp.

Local correction: canonical generation excludes the specific legacy-only Spring Isle row, resolves aliases, retains stable actor IDs, applies canonical names, realms, capital flags and adjacency, and excludes the great-ocean route from immediate movement. Atlas save generation omits Spring Isle and restores saved names and connections. The binary DataTable remains as exported, supporting legacy mode. See [detailed comparison](../TabletopAtlasValidation.md) and [exported table](Diagnostics/TerritoriesDataTable-export.json). The old territory CSV is not authoritative for the runtime asset.

## Local fixes and modifications to preserve

The existing working tree contains prior gameplay reliability work and successive UI integrations. Relevant areas:

- Skald_GameMode / WorldMap: world teardown and initialization guards, stable territory IDs, canonical/legacy setup compatibility.
- Skald_PlayerController / GridBattleManager / FighterPawn / SkaldDice module: authoritative physical results, roll identity and duplicate guards, tie rerolls, action budgets, ability fixes, attack feedback, readiness and tactical activation handoff. Client presentation retains faction dice colours and real physics pose interpolation. The incoming focused-dice tumble amplification was deliberately left out in favor of the locally validated presentation.
- Skald_PlayerController and UI/PhysicalDiceView: preserve grouped strategic dice seats and reset a contest when its round or opening purpose changes. The opening choice widget is cleaned up at EndPlay.
- Skald_TurnManager, GameInstance, BattleLevelManager and battle UI: lifecycle, retreat, repeated attacks, result acknowledgements, overworld restoration, terminal processing and session reset fixes.
- SaveGameWidget / SkaldSaveGameLibrary: guarded save entry, snapshot validation and prior-save protection. The new opening cannot be saved mid-stream.
- Native compact battle/overview HUD, roster/enemy selection, RMB camera controls, cursor handling, deployment/attack/transfer controls, territory card, settings, attack threshold inspection, dice result camera and combat history foundations.
- Development tests and scripts: shared legal movement/attack queries, network match driver, diagnostics, regression fixtures, settings persistence, physical dice and terminal outcomes. Many changes and new source files are local only.

Prior developer-approved terminal policies: zero survivors is a draw; abandonment counts as defeat for the departing player. Retain those policies in legacy mode and reconcile canonical victory conditions explicitly against Volume II before changing them.

## Known issues, discrepancies and independent validation gates

| Priority | Outstanding item |
|---|---|
| Immediate | Headless canonical opening passed default and reversed choices including emulation. Next verify human/AI, explicit tie paths, invalid/duplicate commands, rendered Blueprint/native choice widgets and post-opening save/load. |
| Immediate | U02 network driver uses ordinary winner-choice RPCs and alternating legal batches with smaller final batches. Keep the rules-only/legacy baseline available and add stronger targeted campaign grant, garrison and attack-limit persistence tests. |
| Immediate | Verify atlas canonical realm IDs and adjacency in runtime UI, AI, replication, retreat and save/load. Confirm no extra legacy actor or proximity fallback reintroduces a forbidden route. The asset has known discrepancies listed above. |
| P0 certification | Five distinct completed tactical battles in one match, ordinary conquest victory/defeat and menu return, restored save through normal victory and complete match from initial setup are still unverified. |
| P0 certification | Prior five-battle run certified two tactical returns before a stall. A later run stalled in tactical round 12 with archer positions (19,24) and (37,21) and full health. Distinguish driver/route-scoring behavior from production AI. |
| Environment | Prior preparation/results disconnect cases passed and five packaged DX12 lobby quits passed on retry. Re-run both on current source. Offscreen and rules tests do not certify rendered UI, packaged session discovery on two machines or post-match packaged shutdown. |
| U02 | Canonical reinforcement/realm income and first-turn target limits are implemented with partial validation. U02.1 rounds and fortification budget are validated. Engineering, artifact campaign custody/search/offering and neutral/revolutionary armies are implemented and partially validated. Transport capacity, delayed ocean travel, named roster details, tactical siege and artifact mechanics, retreat/occupation and canonical victory remain incomplete. Existing ordinary sea links currently behave as adjacency. |
| U03-U05 | Resolve tabletop inch scale and measured base-edge movement, elevation, cover, actual path distance, terrain, engagement, per-round priority, normal/bonus/reaction actions, complete damage pipeline, four active factions and 44 canonical fighter profiles. Do not select irreversible movement architecture without developer approval. |
| U06-U08 | Whole-Cost roster locking, persistent survivor identity/Health, healing, capital siege phases, siege crews and structures, Fate deck, unique artifacts, Legendary Warriors, effect timing, and campaign reconciliation remain unimplemented or partial. |
| U00 | Complete atomic review and parity matrix. Verify source hierarchy and all governing exceptions. Original U00 findings describe a pre-integration state and need updates with evidence. |

Historical diagnostic references: [two-return attempt](Diagnostics/NetworkMatch-dhc3y36y-Report.json), [round-12 stall](Diagnostics/NetworkMatch-7vse1ydr-Report.json), [preparation disconnect](Diagnostics/NetworkMatch-tx4w5e72-Report.json), [results disconnect](Diagnostics/NetworkMatch-xzf9drex-Report.json), [packaged quit retry](Diagnostics/NetworkMatch-giw16khp-Report.json).

## Recommended next development tasks

1. Use `codex/skald-u0241-tactical-artifacts` for the current development source. Reconcile required local content dependencies before a clean-checkout build or packaged test. Preserve developer assets and stashes, and rerun the 83-test baseline after changes.
2. Extend the successful headless two-human opening evidence with human/AI and rendered playtests, invalid/duplicate requests, capital budgets, campaign grant/attack-target persistence and saved state. Keep testing through ordinary server commands.
3. Complete the U00 authoritative rule registry and parity classifications for the opening and campaign foundations. Maintain stable source IDs and compare the new runtime implementation with the governing source. Establish versioned canonical records/mode/save schema and persistent identity contracts before wider migration.
4. Implement U02 in small validated increments, beginning with approved campaign phase order, reinforcement/income and first-round rules, then route and transport restrictions, garrison and victory. Fates initialization and draws depend on the approved campaign timing and effect contracts.
5. Resolve D02-D06 tactical measurement, geometry, cover and placement decisions before U03. Preserve existing grid infrastructure where compatible. Build deterministic development-only acceptance fixtures for exact tabletop outcomes and authentic server physical dice integration tests separately.
6. Continue U04-U10 in dependency order, retaining legacy assets/factions and the tested lifecycle. Keep complete-match certification independent from isolated rule tests.

## Reading order for ChatGPT

1. This handoff and the [new opening notes](../TabletopUnification.md).
2. [Source register](SKALD_CANONICAL_SOURCE_REGISTER.md), [U00 summary](SKALD_U00_EXECUTIVE_SUMMARY.md), [progress](SKALD_U00_PROGRESS.md), [canonical data validation](SKALD_CANONICAL_DATA_VALIDATION.md).
3. [Digital index](SKALD_DIGITAL_IMPLEMENTATION_INDEX.md), [parity matrix](SKALD_RULES_PARITY_MATRIX.csv), [canonical registry](SKALD_CANONICAL_RULE_REGISTRY.json).
4. [Architecture audit](SKALD_UNIFICATION_ARCHITECTURE_AUDIT.md), [decision register](SKALD_UNIFICATION_DECISION_REGISTER.md), [dependency map](SKALD_UNIFICATION_DEPENDENCY_MAP.md), [roadmap](SKALD_UNIFICATION_ROADMAP.md), [parity test plan](SKALD_RULES_PARITY_TEST_PLAN.md).
5. [Diagnostic evidence index](Diagnostics/README.md).

The complete local docs/SkaldAudit modernization and milestone reports remain useful secondary context. The current source and approved tabletop documents govern implementation. Do not overwrite developer saves, modify binary assets or engine source without explicit approval, or change established rules to make a test pass.
