# U02.8.5.2 — Breaking the Deadlock validation

## Provenance

- Published tip: `a57bbd4eea17c35f7e3e90908c4ed85d3261e39d`
- Verified direct parent: `298fbbf34f550c8f3df3dc02235707044cad1ce4`
- Integration branch: `codex/skald-u02852-deadlock-integrated`
- Unreal Engine: local UE 5.5.4, Win64 Development. Logs and captures stay under `Saved/Diagnostics`.

## Executed validation

| Check | Result | Evidence |
| --- | --- | --- |
| SkaldEditor and UHT | Passed | `U02852/SkaldEditor.log`, forced header generation, 1 build succeeded |
| Skald and UHT | Passed | `U02852/Skald.log`, forced header generation, 1 build succeeded |
| Default Unreal automation | 98 passed, 0 failed, 0 skipped | `NetworkMatch-9kis9ivd` |
| Measured Battlefield automation | 4 passed, 0 failed, 0 skipped | `NetworkMatch-6_s7e4sd` |
| Champions automation | 4 passed, 0 failed, 0 skipped | `NetworkMatch-0zjus9ng` |
| Python | 51 passed | 23 tests under `Tests`, 28 under `Scripts` |
| Generated catalogs | All three checks passed | Generator `--check` outputs |
| Affected Blueprints | 19 compiled in memory, no packages saved | `U02852/Blueprints.log`, commandlet ended with 0 errors and 0 warnings |

## Ordinary editor play

Normal graphical Editor startup reported `[SkaldPlaytest] EditorDefault=1 FourArmies=1 ArtOfWar=1 Champions=1`. A separate native Selected Viewport PIE request created `UEDPIE_0_Skald_Lobby` and `Skald_Lobby_GameMode_C` on both the normal startup policy and the `-SkaldLegacy` override. The native probes used `-NullRHI` and exercised session creation. They provide no visual or tactical play evidence. Legacy reported all four mode indicators as zero. The explicit measured and Champions command-line profiles ran independently. The optimized-mesh policy follows the same Editor default and checks each asset before falling back to its original mesh. That path was inspected in source.

1. Open `Skald.uproject` normally with UE 5.5.4 after rebuilding the Editor target. Open `/Game/Blueprints/Maps/Skald_Lobby`.
2. In the Play dropdown choose **Selected Viewport** or **New Editor Window (PIE)**. Use **Run Under One Process** for a multiplayer PIE check and start a fresh disposable campaign.
3. Confirm the startup line above. Confirm Kingsworn, Ironfist, Runebound and Omenwood in faction selection, then inspect models, measured attacks and fighter ability sheets in battle.
4. In tactical combat enter `Skald.ValidateBattlefield` in the game console. The report is in `Saved/Diagnostics/Battlefields/<guid>/`.
5. For legacy gameplay restart with `-SkaldLegacy`, or set `[Skald.Playtest]` and `Tabletop=False` in the local `Editor.ini`, then restart. The startup policy is cached. Legendary Warrior elevation remains disabled.

Rendered Selected Viewport and New Editor Window inspection remain open. Windows window discovery failed after retry and reset.

## Deployment and campaign

The candidate prefers a shared traversable region for legal deployment of full open-field rosters. The original legal placement path remains the fallback if the roster cannot fit. Capital and ladder deployment retain their separate path. Survey connectivity is conservative and excludes transient unit occupancy. It cannot prove an approach or attack is legal for a populated board.

The 1600×900 natural scenario reached the lobby, peer identity and territory synchronization, placement completion, connected deployment for five attackers and ten defenders in Ruins, and authoritative tactical attacks with physical dice. Evidence is in `NetworkMatch-hpn7rfnh`. This is an intermediate checkpoint. A complete campaign result requires three natural battles, withdrawal and army reconciliation, artifact custody, campaign return, cold restoration and same-process reset. The reversed emulated run and final certification are tracked separately from the passing rules fixtures.

### Forest Camp console survey

`Skald.ValidateBattlefield` produced ten CSVs covering all 44 canonical profiles in a direct Forest Camp PIE world. The logs are in `U02852/PIE-Forest.log`, with CSVs in `Battlefields/337FF49F437A15D4650A649B5B49C712`. This direct map probe measured static terrain and base clearance. It did not stage a populated battle.

| Cell | Result across all ten groups |
| --- | --- |
| (47,24) | Clear, selected spanning region 0, Z −2276.67 cm |
| (46,25) | Clear, separate region 6 or 18 depending on profile, Z −2147.98 cm |

All 16 surveyed cells from x=45–48 and y=23–26 passed the standing-position check across all groups. The two reported cells are about 129 cm apart vertically and are in different regions even though both are clear. This supports investigating traversal and sight lines at the height discontinuity. It does not establish a collision bug, an inaccessible combat target in a populated match, or a reason to flatten the terrain. Every group had at least two spanning regions. Legendary Warrior and siege policies were preserved.

All 27 portable C++ test executables ran, including the new BattlefieldRegions suite and the TrialRoute tests.

Sixty-four route captures from the two Unbroken Forest Camp attempts replayed with identical query order and decisions on the integrated portable planner (exit 0, `U02852/PriorRouteReplay.log`). This validates replay reproducibility, not combat completion or production AI navigation.

### Live widescreen progress

The 1600×900 host and guest passed the natural capital-revolt checkpoint. The authority returned to the campaign with the original faction, issued one logged return release, restored the reinforcement phase, and entered populated Forest Camp neutral conquest. Connected deployment selected shared region 0 for all 12 attacking and three defending fighters in Forest Camp. The first tactical environment took approximately 30 minutes of wall time from entry to return. Host pulse sampling observed a 38.343-second gap during the first map load, followed by resumed networking and tactical progress. The earlier multi-minute host gap and GPU device hang had not recurred as of this checkpoint. Evidence is in the peer logs for `NetworkMatch-hpn7rfnh`.

These results leave the full three-battle chain, withdrawal, post-chain cold restoration, same-process reset, reversed ultrawide run and populated production AI certification open. The reversed run was queued after widescreen to avoid running two DX12 capture pairs at once. No watchdog thresholds or gameplay outcomes were changed.

### 1600×900 rendering

Inspected the actual host and guest offscreen DX12 `Tactical-Inspection` captures and the host `Tactical-Planning` capture in `NetworkMatch-hpn7rfnh`. Both peers rendered battlefield geometry, models or their visible bases, and the same confirmed initiative faces (5 and 1). The guest showed multiple visible miniatures with health bars. The host camera angle hid some models behind foreground rocks during artifact preparation. A small die obscured part of the host initiative title, and the guest announcement used the legacy label “Orc Faction.” These are open presentation issues. The images establish rendered tactical output at widescreen. They do not establish manual PIE interaction or ultrawide rendering.

The populated Forest Camp routes reached legal attack contact at 17:07:52. A RUN-01 approached from (29,40) to (27,41), reduced its remaining measured cost to an attack position to zero, and started an ordinary attack with one action remaining. Neighboring route calls in that sample took roughly 58–76 ms. This is a driver observation, with no separate production AI performance claim.

### Campaign replay commands

```powershell
python Scripts/test_network_match.py --tabletop --four-armies --art-of-war --champions --natural-revolts --tactical-artifacts --warband-chain --withdrawal --forest-chain --capture-tactical 1600x900 --timeout 4800
python Scripts/test_network_match.py --tabletop --four-armies --art-of-war --champions --natural-revolts --tactical-artifacts --warband-chain --withdrawal --forest-chain --capture-tactical 2560x1080 --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 4800
```
