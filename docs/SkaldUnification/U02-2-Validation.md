# U02.2 local integration and validation

Integrated source 78b6417c1a0c7c651ec869f63d74ff770e97a8ba, based on d393ade1f58cc46e38167f7828cfaa2d92049aff. Tested with the existing local assets and Unreal Engine 5.5.4 Win64 Development Editor. The canonical reference is Volume II §§3.4–3.5, 4, 5, 7.2 and 7.6 (amendments through #105, Map Revision 02).

## Implemented corrections

- `AWorldMap::RegisterTerritory` removes invalid cached actor entries; `UnregisterTerritory` and `ATerritory::EndPlay` remove departing actor references and clear their selection. Prior to correction the client cache doubled to 84 entries after battle travel, blocking the settled 42-territory checkpoint. The host had 42. Following the correction both peers completed the checkpoint and agreed on final ownership, army counts, unrest and neutral state.
- `ATurnManager::ResolveGridBattleResult` requests immediate replication of the reconciled source and target and includes the revolt/neutral-defense flags in the battle report. `ASkaldPlayerController::ClientPresentBattleReport` explains neutral outcomes without implying the proxy commander conquered the territory.
- `ATurnManager::ChooseRevolt` has a development-editor-only injected check/board input, used by the controlled fixture. Ordinary gameplay continues using authoritative random checks and physical tactical dice. The live driver creates prior-conquest unrest after ordinary opening, issues standard validated commands and compares public state after the revolt opening. It uses the existing controlled tactical smoke ending after attack presentations. Natural victory is still uncertified.
- `CampaignRevoltTest.cpp` exercises actual local faction data, a disposable save with a pending faction decision, continued opening, retreat, neutral creation/growth/conquest, immediate recapture and AI capital preparation. It additionally exercises attack preparation against a populated neutral, proxy faction and commander, and retreat rejection.

## Actual results

| Run | Outcome |
|---|---|
| Incoming source | Build successful; 71 existing Unreal tests passed. |
| NetworkMatch-6r65xban | 16-action build passed in 44.28 seconds; 74 tests passed. |
| NetworkMatch-ynlnpjnz | Final four-action incremental build passed in 11.17 seconds; 74 tests passed (48 clean, 26 with warnings, zero failed/skipped). |
| NetworkMatch-myejhhq7 | Before cache correction, execution budget exceeded; client logged 84 territory entries. |
| NetworkMatch-gb69nts8 | Default choices, 28 opening batches; all five checkpoints passed; 79.47 seconds. |
| NetworkMatch-swrt904f | Reversed choices, 35 ms lag, 1% loss, 5 ms jitter; all five checkpoints passed; 81.43 seconds. |

Both controlled live runs resolved three checks in one opening (two uprisings, one loyal), performed a regular withdrawal and capital tactical battle, verified matching tactical dice, restored original factions, and awarded reinforcement only after all checks. Host/client final complete state matched. The runner stops its processes after the checkpoint; process exit code 1 with stopped_by_runner true does not certify normal shutdown. These are same-machine headless editor network tests. Six Python tests and four portable C++ suites passed, including 1,920 revolt roll combinations. Prior local diagnostics contain the complete logs.

## Battlefield overrides and roster data

The native `RevoltMaps` defaults use existing cooked-list assets below `/Game/Blueprints/Maps/`. The capital revolt actually streamed Ruins_01 in both live scenarios.

| Board | Map | Local inspection |
|---|---|---|
| Wilderness | DesertMaps/DesertMap_02 | 57 actors, rocks and grid. |
| RuinedTown | Ruins/Ruins_01 | 377 actors, broken walls and stone structures. |
| Village | ForestMaps/Skald_BM_Forest_Camp_01 | 446 actors, tents, barricades and forest. Settlement approximation. |
| FortDefence | Skald_BM_Desert_01 | 27 actors, tents and six barricades. Fortification approximation. |
| Town | Ruins/Ruins_01 | Temporary built-up battlefield; intact town asset remains needed. |

The local FighterTable export contains 123 rows across all 12 selectable digital factions. Each contains cost-one fighters. `Skald.Campaign.Revolt.LocalRosterCosts` verified an exact-cost roster for each faction at each integer budget 1–120 (1,440 combinations), legal indices and faction identity. Individual fighter spawning and tabletop-specific 44-profile parity remain separate requirements for U05.

## Outstanding discrepancies and validation

- Dedicated canonical board dimensions, intact town, village and fort geometry need asset work and rendered checks. The overrides reuse existing maps without saving or editing binary assets.
- Capital garrison fighters still use pooled costs. Partial evacuation, named assignments, empty neutral capital ladder requirements, maritime capacity, artifacts/Fates and four-faction canonical migration remain dependent on later systems.
- Live AI revolutionary combat through natural conclusion, populated neutral tactical conquest, actual live save travel followed by a completed revolt battle, final-territory elimination following revolt, packaged execution and separate-machine verification remain outstanding. Save restoration and AI preparation have authority-world automation coverage. Populated neutral preparation and no-retreat validation have authority-world coverage.
- Play the same current match manually as either seat, check revolt HUD choices and result notices, inspect all five maps, save at pending faction choice and reload, finish natural combat, and verify reinforcement after the final check. Repeat with an AI commander and separate network machine.
- Full match certification through victory remains outstanding. No canonical gameplay stat, original source document or developer asset has been removed.

Reproduce using `python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --build --rules-only --timeout 240`, then `--tabletop --revolts --timeout 120` or `--tabletop --revolts --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 150`.

The reversed two-round campaign regression (NetworkMatch-2mvyhldu) also passed under 35 ms latency, 1% loss and 5 ms jitter, including fortification limits and matching final public state.

Ten campaign and HUD Blueprints compiled in memory (U022-Blueprints), commandlet exit 0, zero errors or warnings, no packages saved. The initial synchronization regression NetworkMatch-4dnsd9us compared the first visible overview frames prematurely. Its later public-state samples matched within one second. The observation-mode runner now requires the existing settled public-state agreement checkpoint rather than immediate equality of the first visible frame. Other checkpoints retain their comparisons.

The corrected observation regression NetworkMatch-wezhs_v8 passed all 15 checkpoints under 35 ms latency, 1% loss and 5 ms jitter, including tactical dice agreement, battle result display and closure, strategic turn resumption and settled public-state agreement.
