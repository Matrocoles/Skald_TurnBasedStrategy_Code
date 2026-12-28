# U02.8.5 Trials of Champions validation

The published Trials commit `3d33fcda6f70395624ab9a658fb9413812c38162` has the verified Omenwood checkpoint `7b92421be8c348fb01ad72b036f8420a4f609ccc` as its direct parent. The integration branch is `codex/skald-u0285-trials-integrated`. Champions remains opt-in and live Legendary Warrior elevation remains disabled.

## Builds and regression

UE 5.5.4 SkaldEditor and Skald Win64 Development built successfully both before and after the Argoth correction. Explicit UHT completed with warnings as errors. The first standalone UHT invocation supplied a log path used by two writers. Running without that custom path resolved the sharing error.

| Check | Executed result |
| --- | --- |
| Default Unreal | 97 passed, zero failed or skipped. Final rerun `NetworkMatch-qxhjo7wr`. |
| Measured Battlefield Unreal | Four passed, zero failed or skipped. Final rerun `NetworkMatch-gzeo9_tl`. |
| Champions Unreal | Four passed, zero failed or skipped. Final rerun `NetworkMatch-iai7kpiz`. |
| Portable C++ | 26 MSVC C++17 suites with warnings as errors, including `TrialRoute.cpp` |
| Python | 46 passed across Tests and Scripts, including five Trials tests |
| Catalogs | Four Armies, weapon profile and Champions generator checks passed |
| Blueprint commandlet | Checked 19 in memory with zero warnings or errors and saved no packages |
| Win64 package | Iterative cook and Pak/IoStore stage succeeded. DX12 offscreen lobby startup and clean exit passed in `NetworkMatch-nijbo_tc` (PID 18076, exit 0). |

## Combat progression

The Omenwood round-39 stall occurred on the streamed Forest Camp battlefield with three survivors at opposite edges. The earlier driver required resting clearance at intermediate anchors, which excluded legal friendly transit. Trials separates transit from legal stopping cells, searches from legal attack anchors against all enemies, and verifies destinations with the ordinary movement preview. Production tactical AI and the driver use the same planner through separate activation paths.

The first replay reused the original scenario arguments and network emulation. No deterministic map-and-physics replay seed was available in the original logs. The replay selected a different capital and streamed Ruins for that battle, so its results cannot certify the exact Forest Camp state. Before interruption, the host recorded 236 driver decisions, including 192 selected destinations, and the guest recorded 60 selected destinations in 60 decisions. The host resolved 115 attacks. The last sampled host route reported zero legal attack anchors against the remaining enemy. These logs contain no production-AI route decisions.

An optimized MSVC benchmark of the portable search kernel on a synthetic 48×48 board with 15 allied transit-only cells and 15 goal cells took 0.268 ms median and 0.278 ms p95 across 1,000 iterations. It excludes Unreal attack-anchor generation, terrain and movement queries.

The restarted campaign (`NetworkMatch-4lp4mme3`) replayed the original capital at site 11 and finished that tactical battle naturally. The guest then logged a connection timeout, and the host recorded abandonment and moved to EndScreen. The replay did not reach the populated neutral conquest or Forest Camp withdrawal battle. It produced no postbattle campaign snapshot for cold restoration.

## Argoth fixture

`NetworkMatch-e2fqnfbo` reached Attack after ordinary lobby and placement but never prepared the battle. The fixture seeded the exact fighter cost into the attacking territory. An ordinary territory must retain one troop point at its origin. The fixture also inferred the host seat from local ownership, which inverted the guest's profile cost lookup. `NetworkMatchDriver.cpp` now seeds the retained point and derives the host seat from ownership and peer role.

Argoth uses a disposable fixture with controlled placement and a smoke-test conclusion. Its identity and camera results do not certify natural battle completion.

The corrected Kingsworn–Ironfist run (`NetworkMatch-h7_6nuhq`) passed at 1600×900 with normal opening choices. Both peers observed the requested KIN-04 and IRN-04 profiles. Rendered friendly sheets showed the Human Two-Handed Mace at 22 HP and Orc Two-Handed Axe at 30 HP, with the correct Break Line and Skull Splitter labels. The smoke also passed dice agreement, report dismissal and public-state convergence. The ability panels were locked in these captures.

The reversed Runebound–Omenwood reference run (`NetworkMatch-cpvbebms`) reached the battle, displayed RUN-01 and OME-04 on both peers, and returned to the campaign. The same-machine 2560×1080 captures showed readable Iron Stance and Counterthrust labels but checkerboard placeholders in both early portrait captures. The run failed the requirement for two synchronized attack rolls. The authority's first physical roll settled after two rethrows and approximately 48 seconds of wall time. Only the second result appeared in the guest dice probe.

The dice manager previously removed the record of an expired remote presentation before the reliable authority result could arrive. It now keeps a bounded record of expired remote roll IDs and expected die counts. One result with the expected count and valid faces can complete that roll after the actors have been removed. A reset or world teardown invalidates the retained record. The focused fixture covers late delivery, malformed and duplicate results, unknown IDs, and match reset.

Both targets compiled with the late-result correction, with the Editor built in the diagnostics project while the earlier multiplayer build was in use. Default automation on the corrected build passed all 98 tests, including the new fixture (`NetworkMatch-ujel68lu` in the diagnostics project). The first corrected Measured Battlefield run timed out while trying to launch UnrealBuildTool. An independent retry passed four Measured Battlefield and four Champions tests with zero failures or skips (`NetworkMatch-ywy_jpix`, `NetworkMatch-fuuyente`). The first corrected ultrawide retry stopped before territory IDs converged. The second passed both-peer dice agreement and campaign return in the same reversed fixture (`NetworkMatch-70k9lez0`). The controlled Unreal fixture specifically verified the expired-presentation path.

| Pair | Profiles | Normal 1600×900 | Reversed 2560×1080 with 35 ms latency, 1% loss and 5 ms jitter |
| --- | --- | --- | --- |
| Kingsworn–Ironfist | KIN-04, IRN-04 | Passed, `NetworkMatch-h7_6nuhq` | Original startup timed out, `NetworkMatch-tsvcoop2`. Corrected retry reached battle round but missed the first attack, `NetworkMatch-hdx6k0r7`. Alternate KIN-01/IRN-01 passed, `NetworkMatch-2pt8kdrr`. |
| Kingsworn–Runebound | KIN-01, RUN-01 | Passed, `NetworkMatch-d0kc5kjj` | Passed, `NetworkMatch-gc80vl9s` |
| Kingsworn–Omenwood | KIN-04, OME-04 | Passed, `NetworkMatch-gcpi61be` | Passed, `NetworkMatch-ku1xb39q` |
| Ironfist–Runebound | IRN-04, RUN-01 | Passed, `NetworkMatch-benxycwn` | Passed, `NetworkMatch-d45_9o5h` |
| Ironfist–Omenwood | IRN-04, OME-04 | Passed, `NetworkMatch-pdut1ujh` | Passed, `NetworkMatch-nj3nf3oa` |
| Runebound–Omenwood | RUN-01, OME-04 | Initial battle return timed out, `NetworkMatch-9pp93h9m`. Corrected retry passed, `NetworkMatch-vj6o759d`. | Passed on the matrix run, `NetworkMatch-lqu2y0v4`. Corrected retry also passed, `NetworkMatch-70k9lez0`. |

All six faction pairings completed in both opening-choice modes after retries, with an alternate roster for the reversed Kingsworn–Ironfist case. Both friendly fighter sheets were visually inspected for the twelve passing pairing cases. They showed the requested identities and readable locked ability captions. The early ultrawide Runebound–Omenwood and alternate Kingsworn–Ironfist captures showed intermittent checkerboard portraits. The completed reversed Runebound–Omenwood matrix capture displayed both portraits. The smoke runs do not prove ability expenditure or round refresh for each profile.

The explicit decline and server-timeout retries passed in `NetworkMatch-x965c3i2` and `NetworkMatch-6h3qow_v`. The harness required wrong-controller rejection for both, actual timer expiry for the timeout, and overworld return.

## Ability coverage

The [44-profile coverage register](U02-8-5-AbilityCoverage.md) records per-profile catalog and authority fixture coverage. Live unique-effect validation, physical versus numeric equivalence, and proof of route-search timing inside Unreal remain separate gates.

Diagnostics and screenshots remain local under `Saved/Diagnostics/U0285` and the referenced run directories.
