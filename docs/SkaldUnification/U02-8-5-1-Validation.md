# U02.8.5.1 Unbroken Campaign validation

Integrated `15eb612e8727e6e1018fc5bda44c6903e1df6aa3` from its verified parent `ea77ef6f2a5241e3b54459606b37e76f95d53249` on `codex/skald-u02851-unbroken-integrated`. Existing local assets, saves, settings and stash remained in place. Champions is opt-in and Legendary Warrior elevation remains disabled.

## Original timeout

In `NetworkMatch-4lp4mme3`, the host logged natural battle completion at 05:21:46 UTC. Its battle level unloaded at 05:22:41. At the next restoration retry it marked travel pending. The next network dispatch logged a 567.95-second gap, and the guest logged its normal 60-second connection timeout at 05:23:53. The host subsequently processed the disconnect as abandonment. This shows a host tick gap around restoration. The logs do not identify which load, stall or scheduling event caused it.

The candidate limits the reliable release multicast to one per resolution token while allowing local restoration retries. Release flags are set before engine callbacks and cancellation before first load can settle without a previous loaded tick. No network timeout or tactical watchdog was extended.

## Build and checks

- UE 5.5.4 UHT ran with warnings as errors. The first Editor link found `UnrealEditor-SkaldDice.dll` held open by two orphaned headless workers from the disconnected Trials run. Only those two test workers were stopped. The root Editor and Game Win64 Development targets then built.
- All 26 portable C++17 suites passed with MSVC warnings as errors. `TrialRoute.cpp` verifies the seeded boards, valid replay, and malformed or trailing record rejection. Both Python discovery sets passed, 51 tests total. All three catalog generation checks passed.
- The root Editor build passed 98 default, four Measured Battlefield and four Champions tests with zero failures or skips. The Blueprint commandlet checked 19 assets in memory with zero errors and warnings.
- After the local portrait changes, the isolated Editor rebuilt and again passed 98 default, four Measured Battlefield and four Champions tests with zero failures or skips. The root Win64 Development Game target also rebuilt. Its executable and receipt were copied into the isolated project for the clean cook.
- The fresh isolated cook completed all 3,948 packages. The first stage failed because the isolated project lacked receipt-listed DX12 and other runtime libraries. Copying those dependencies and restaging the fresh cook succeeded. The resulting package reached the lobby and exited cleanly offscreen (`NetworkMatch-2xti18cd`, PID 10116, exit 0). Packaged tactical combat was not exercised by that launch check.

## Local portrait correction

Native fighters are spawned before the authority assigns the portrait reference, so the original BeginPlay preload missed that path on the listen host. The authority now invokes the same preload as the replicated update immediately after assignment. In the compact HUD, the large friendly and opposing fighter sheets now use the same nonblocking readiness checks and tinted fallback as the portrait buttons. This also removes the synchronous portrait load from compact fighter-sheet refresh. Legacy widgets retain their existing getter.

The corrected diagnostics Editor built successfully. RUN-01 versus OME-04 passed at 1600×900 (`NetworkMatch-7bll_rgr`), including dice agreement and campaign return. All four friendly and opposing sheet captures showed the correct portraits, with readable stats and ability captions. The peak sampled dedicated GPU use was 2,296.2 MiB on the host and 2,092.3 MiB on the guest. The first 2560×1080 attempt (`NetworkMatch-di6_f8ac`) lost the guest to `DXGI_ERROR_DEVICE_HUNG` before match identity. Its last observed per-process peaks were 1,806.8 and 2,078.2 MiB. These Windows counter samples are per-process and do not capture brief allocation spikes or prove that memory caused the device removal. Missing-asset injection and rapid-selection stress remain separate validation cases.

## Live validation

The two Forest Camp runs, the unforced chain and cold saves use distinct local diagnostics. In an early sample of the widescreen run (`NetworkMatch-qcqum4a1`), the host selected 80 of 85 routes and the guest selected all 50. Median search time was 64.74 ms on the host and 107.08 ms on the guest. The longest sampled search was 235.59 ms. These timings include Unreal queries and recording overhead, and were collected during concurrent local testing.

The five host failure recordings in that sample reproduced with the portable replay. Four had no connected route and one had no accepted stop. The self-contained trace preserves the queried edge costs and preview outcomes. It cannot reconstruct the Unreal scene. The sample contained no production AI route records. The [44-profile register](U02-8-5-AbilityCoverage.md) remains the certification baseline for ability effects.

The first widescreen run completed the capital revolt naturally in round 13. The authority recorded five attacker casualties, zero defender casualties and exactly one release for the resolution token. Both peers reached `RevoltBattleReturned` and the next populated neutral battle. The largest sampled driver tick gaps through the return were 17.914 seconds on the host and 14.253 seconds on the guest. These are diagnostic sample gaps and do not measure a single engine operation.

The same run completed the populated neutral conquest and reached the third battle in Forest Camp. The server accepted one withdrawal per side. During the third battle, all 32 retained route recordings from the two rolling buffers reproduced offline. These recordings establish consistent planner behavior for the captured inputs. They do not establish that every remaining fighter could legally reach an attack position.

The widescreen report stopped on the unchanged tactical watchdog at round 16 after combat last occurred in round 12. The final defender was at `(47,24)` with 17 HP. The host still found one legal attack anchor at `(46,25)`, but no connected route to it from any of its ten surviving fighters. The guest also found legal attack anchors without a connected route from its final position. Both advanced through activations, and no dice were pending. This reproduces the Forest Camp progression failure with different unit positions from the historical round-39 case. The tape records accepted edge costs or rejection, so it cannot distinguish a particular terrain obstruction from the other reasons an edge was rejected. No third-battle result or disposable withdrawal save was created.

The stored trace for the foremost attacker at `(46,21)` found only 13 anchors connected to `(46,25)`, all within x=43–46 and y=24–28. Of the 98 queried edges, 57 had an accepted cost and 41 were rejected. No queried edge exceeded that fighter's budget. In this trace, raising a movement budget would therefore not address the recorded disconnection.

The completed report contained two distinct authority release events and no connection timeout. Its final `return_diagnostics` recorded 1,328 pulses on each peer. The largest sampled gap was 17.914 seconds on the host and 14.253 seconds on the guest.

The reversed 2560×1080 Forest Camp scenario with 35 ms latency, 1% loss and 5 ms jitter is recorded as `NetworkMatch-pff4hjy6`. The separate unforced headless scenario is `NetworkMatch-ykcqgf11`. Both passed opening placement and entered their capital battles. Final outcomes for these runs are pending.
