# U02.5 | Maritime transportation and Auto Deploy validation

Incoming `2f975f57e3ceb3ee472fbca87cc6bf7aef0f88de` is a direct descendant of validated `befe2cab90cce050d54a7ac920aeee2e3ea2243c`. The local UE 5.5.4 source engine, existing assets, developer modifications, configurations, saves and stash are retained. Governing rules reviewed in Volume II sections 4, 7.7, 9.4, 10, 13 and 15 (amendments through #105). See the [incoming scope](U02-5-Maritime.md).

## Executed baseline and integration corrections

| Check | Result |
|---|---|
| UHT and incoming editor build | Passed, `NetworkMatch-r32csn2t`, 19 actions, 342.95 seconds |
| Incoming Unreal automation | 85 passed, zero failures/skips |
| Eight portable C++ suites | Passed with MSVC C++17 `/W4 /WX`, 84 bidirectional connections, 1,080 capacity and 1,200 attrition/escort cases among the coverage |
| Python | 17 passed |
| Initial normal Auto Deploy smoke | `NetworkMatch-t6am_ax8` reached battle return; the first overview samples were 6 versus 5 source troops. Runner failed before checking settled state. |
| Normal Auto Deploy with settled-state observation | Passed, `NetworkMatch-raojiu44`, 28 batches, both seats delegated 64 after manually placing five, synchronized dice, battle report and final public state |
| Reversed Auto Deploy, 35 ms lag, 1% loss, 5 ms jitter | Passed, `NetworkMatch-n4i_6su9`, 28 batches and settled-state comparison |
| Auto Deploy across two campaign rounds | Passed, `NetworkMatch-5_411sp9` |
| Manual campaign across two rounds | Passed, `NetworkMatch-wcsy7pnp` |
| Engineering and tactical artifact transfer | Passed, `NetworkMatch-3bujntzp` |
| Artifact search and duplicate rerolls | Passed, `NetworkMatch-uc4txhfb` |
| Controlled revolt and capital withdrawal | Passed, `NetworkMatch-_11a3oce` |
| Expanded Maritime fixture + Harbour configuration | Editor build passed, `NetworkMatch-_au_v00x`, 85 passed, zero failures/skips |

The default Auto Deploy battle smoke now requires the existing settled public-state comparison. It preserves the first-return checkpoint, then verifies public state convergence across peers and matching dice and report presentation. The initial transient discrepancy was not evidence of persistent gameplay divergence.

The expanded maritime fixture exercises actual authority-side Fortification, a reverse crossing without access to the other shore's ferry, a legal alternative land route, capacity of 20 versus 21, two distinct ferry actions, delayed embarkation, unique relic custody, the next player's opening D10 and exact attrition, reinforcement Auto Deploy, arrival during Attack, and repeated landing rejection. Disk fixtures use isolated slots and validate manifest, custody and recorded attrition. The live multiplayer scenarios separately exercise actual manual opening followed by automatic placement and reinforcement.

## Harbour and UI

`Skald_BM_Island_01` is the closest existing island/coastal battlefield. Previous local level inspection recorded 425 actors, a grid overlay and grid trunk obstacles. It is already on the cook list. The native `RevoltMaps` Harbour override and a fallback for older Blueprint defaults select this map on ordinary sea assaults and ocean landings to non-capitals. A dedicated canonical Harbour layout remains outstanding.

The Voyages modal included itself in `HasTroopDialog()` and thereby invalidated its own availability on HUD refresh. The update now distinguishes entering the chart from maintaining an already-open chart. Other modal restrictions and turn eligibility remain. Ocean landing artifact planning suppresses the leave-at-origin button and rejects the corresponding authority command because the traveling artifacts are already embarked.

## Remaining tabletop discrepancies

The incoming rules support a single ocean fleet per player, automatic minimum capacity selection, automatic surplus-equipment salvage, stationary ordinary ferries and basic adjacent transport. Canonical player-selected jettison, multiple independent fleets, explicit attack baggage, collecting/depositing equipment at intermediate holdings, whole-fighter sea retreat allocation and survivor return voyages require further work. The existing grid has no complete tactical withdrawal representation. Fates, named Legends and physical D10 presentation remain dependent on later work. Dedicated Harbour geometry, capital siege deployment, separate-machine tests and packaged certification remain open. No binary assets are published.

## Runtime validation continued

| Check | Result |
|---|---|
| Original natural revolt and populated neutral conquest | Passed, `NetworkMatch-lg3_ufzq`, 924.84 seconds, 75 matching rolls (51 capital revolt, 24 neutral combat), legitimate neutral conquest and reconciled army/owner state |
| In-memory Blueprint commandlet | Passed, 17 Blueprints, zero errors/warnings, no saves |
| Editor build after chart and Harbour corrections | Passed, `NetworkMatch-k1_nco64`, 85 passed, zero failures/skips |
| Rendered 1600?900 with Auto Deploy and Engineering | Passed, `NetworkMatch-b9ubcdsr`, actual widget click for Auto Deploy, Voyages open/next/close and War Council/baggage confirmations on both peers |
| Rendered 2560?1080 with reversed initiative and 35 ms/1%/5 ms emulation | Passed, `NetworkMatch-zwrov9m_`, same workflow on both peers |
| First natural maritime fixture | Stopped, `NetworkMatch-4ezkl7cb`. Round two was reached with no seeded eligible ordinary-sea revolt route. The controlled fixture was corrected to select and, if required, establish a legal prior-conquest coastal holding exchange before the normal revolt and battle commands. |
| Final editor build with standalone fleet driver and UI labels | Passed, `NetworkMatch-_dn01vg8`, 85 tests, zero failures/skipped |
| Standalone at-sea save/relaunch | Passed, `ArtifactStandalone-cweokkgm`, two processes exited 0. A controlled starting board from the previous natural conquest snapshot supplied one boat and a relic at an owned ocean endpoint. The actual ordinary attack or Fortification RPC launched ten points. Manifest, departure subtraction, no delivery, artifact and boat custody were checked before saving, then loaded and compared in a separate process. |

The screenshots at both resolutions show the native chart and action tray with legible capacity and route labels, working modal input, disabled launch controls for insufficient capacity, and the actual five-point manual deployment before the Auto Deploy button. The short baggage caption and phase-specific guidance were improved after those captures. Screenshots remain local. The save fixture also round-trips a recorded D10 and surviving points after attrition. Separate-process post-attrition restoration was subsequently executed and passed as recorded below.

The standard resolution recheck `NetworkMatch-nmfz4_po` passed all campaign and widget checkpoints after the baggage-caption and phase-guidance changes. The capacity caption was then shortened to prevent a numeric line wrap at 1600?900.

## Final maritime scenario and persistence

- `NetworkMatch-3ojw4g4d` passed in 877.73 seconds. Two natural battles completed with 55 matching physical rolls. The ordinary sea assault from territory 37 to 5 selected `/Game/Blueprints/Maps/Skald_BM_Island_01`, committed 12 points and retained ten survivors. Both peers verified target owner 257, no remaining neutral force, recovered relic mask 32 and one stationary boat at the origin with zero at the target. The controlled prior-conquest fixture retained the normal post-seed command validation and natural combat. The three preceding revolt checks, capital battle, reinforcement grant and faction restoration also passed.
- `NetworkMatch-cnzqtdlb` compiled and passed all 85 Unreal tests (57 clean, 28 with warnings; both maritime tests clean). The expanded authority fixture also verifies stale reinforcement Auto Deploy, invalid and duplicate scuttling, no action charge and equipment escort rejection.
- `ArtifactStandalone-8taa3wya` passed all four independent stages. The ten-point fleet departed through the ordinary RPC, was saved at sea and restored, then a controlled opponent-end-action fixture resumed normal authoritative opening. The actual D10 was 1, four points were lost and six survived. The post-attrition snapshot was saved in Reinforcement and independently restored, including exact die, survivors, manifest, artifact custody and turn. All four processes exited zero. The controlled rival-end-action checkpoint isolates the crossing from unrelated due revolt resolution; it does not assert an uninterrupted normal multiplayer turn.
- Final 1600?900 `NetworkMatch-p2b2jmqx` and 2560?1080 `NetworkMatch-75fy4o56` passed after the capacity label refinement. Inspection confirms a single-line point/boat label, distinct sea/ocean descriptions, phase-specific reasons, working next route and close controls, and the native Auto Deploy switch after the manual batch. The wide scenario used 35 ms lag, 1% loss and 5 ms jitter.
- The standalone save after the new maritime victory initially timed out in `ArtifactStandalone-m_sbvkt5`, and targeted diagnostics in `ArtifactStandalone-wf49m6t9` and `ArtifactStandalone-tuaj5ooj` established that the restored board agreed, but saving the recreated player roster failed its identity validation. During restoration the human player was the former remote seat, registered ahead of the restored AI while saved player entries remained in the old order. The AI's temporary ID zero could overwrite the human's cached snapshot by array index. `RegisterPlayer` now matches existing cached seats by stable ID or an unassigned slot. A temporary validation probe was removed after isolating the rejection. The adaptive unity build also exposed an existing duplicate anonymous helper name in GameMode/BattleGameMode; the GameMode helper was renamed without changing its behavior.

- The identity fix passed the UE 5.5.4 Win64 Development Editor build and all 85 tests in `NetworkMatch-k7jwdg7g`. The exact previously failing maritime post-conquest snapshot passed both independent `BattleSave` and `BattleRestore` stages in `ArtifactStandalone-fnvtfeqv`, both processes exit 0. No save validation rule was weakened.

- After the stable-ID correction, normal Auto Deploy `NetworkMatch-nc_jr9bh` and manual campaign `NetworkMatch-yyvhxu7b` passed again. `ArtifactStandalone-9f4sjkbg` repeated all four fleet save/relaunch stages with normal exits. The first final reversed/emulated run `NetworkMatch-fl83vhp7` timed out at `MatchIdentity`; the remote log ceased progressing during lobby-to-match seamless travel, before territory placement. Earlier emulated opening and rendered campaign scenarios passed. The retry `NetworkMatch-5br5mxfh` passed the entire 14-checkpoint smoke, 28 alternating placements, matched rolls and settled public state at 35 ms lag, 1% loss and 5 ms jitter. The intermittent travel timeout remains an open observation.

## Verification boundaries

The native maritime authority fixture and the standalone fleet stages cover delayed travel, capacity and escorts, D10 attrition, friendly arrival, duplicate rejection and persistence. The natural multiplayer sea assault verifies a populated neutral conquest on the island board, artifact custody and stationary ferry use. A hostile great-ocean landing played through a natural tactical battle, changed ownership at both endpoints during transit, full loss and retirement in a live match, a consecutive artifact-free fight after the maritime capture, actual same-process quit/start reset, and separate-machine/packaged tests remain open. The game-mode setup opt-in is cleared in `FinishBatches`, manual fresh sessions passed and the general match-reset fixture passed; the specific same-process Auto Deploy opt-in reset has not been executed interactively. Where the tabletop requires player choices for cargo jettison, multiple fleets, and tactical withdrawal, the existing narrower implementation is retained and the gaps are explicit.
