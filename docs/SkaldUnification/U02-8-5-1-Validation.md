# U02.8.5.1 Unbroken Campaign validation

Integrated `15eb612e8727e6e1018fc5bda44c6903e1df6aa3` from its verified parent `ea77ef6f2a5241e3b54459606b37e76f95d53249` on `codex/skald-u02851-unbroken-integrated`. Existing local assets, saves, settings and stash remained in place. Champions is opt-in and Legendary Warrior elevation remains disabled.

## Original timeout

In `NetworkMatch-4lp4mme3`, the host logged natural battle completion at 05:21:46 UTC. Its battle level unloaded at 05:22:41. At the next restoration retry it marked travel pending. The next network dispatch logged a 567.95-second gap, and the guest logged its normal 60-second connection timeout at 05:23:53. The host subsequently processed the disconnect as abandonment. This shows a host tick gap around restoration. The logs do not identify which load, stall or scheduling event caused it.

The candidate limits the reliable release multicast to one per resolution token while allowing local restoration retries. Release flags are set before engine callbacks and cancellation before first load can settle without a previous loaded tick. No network timeout or tactical watchdog was extended.

## Build and checks

- UE 5.5.4 UHT ran with warnings as errors. The first Editor link found `UnrealEditor-SkaldDice.dll` held open by two orphaned headless workers from the disconnected Trials run. Only those two test workers were stopped. The root Editor and Game Win64 Development targets then built.
- All 26 portable C++17 suites passed with MSVC warnings as errors. `TrialRoute.cpp` verifies the seeded boards, valid replay, and malformed or trailing record rejection. Both Python discovery sets passed, 51 tests total. All three catalog generation checks passed.
- The root Editor build passed 98 default, four Measured Battlefield and four Champions tests with zero failures or skips. The Blueprint commandlet checked 19 assets in memory with zero errors and warnings.

## Local portrait correction

Native fighters are spawned before the authority assigns the portrait reference, so the original BeginPlay preload missed that path on the listen host. The authority now invokes the same preload as the replicated update immediately after assignment. In the compact HUD, the large friendly and opposing fighter sheets now use the same nonblocking readiness checks and tinted fallback as the portrait buttons. This also removes the synchronous portrait load from compact fighter-sheet refresh. Legacy widgets retain their existing getter.

The corrected diagnostics Editor built successfully. The first 1600×900 captures from RUN-01 versus OME-04 (`NetworkMatch-7bll_rgr` in the portrait diagnostics project) showed the correct portraits on all four friendly and opposing sheets, with readable stats and ability captions. A missing-asset injection and rapid-selection stress test are separate validation cases.

## Live validation

The two Forest Camp runs, the unforced chain and cold saves use distinct local diagnostics. In an early sample of the widescreen run (`NetworkMatch-qcqum4a1`), the host selected 80 of 85 routes and the guest selected all 50. Median search time was 64.74 ms on the host and 107.08 ms on the guest. The longest sampled search was 235.59 ms. These timings include Unreal queries and recording overhead, and were collected during concurrent local testing.

The five host failure recordings in that sample reproduced with the portable replay. Four had no connected route and one had no accepted stop. The self-contained trace preserves the queried edge costs and preview outcomes. It cannot reconstruct the Unreal scene. The sample contained no production AI route records. The [44-profile register](U02-8-5-AbilityCoverage.md) remains the certification baseline for ability effects.
