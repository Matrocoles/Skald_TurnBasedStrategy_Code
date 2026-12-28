# U02.8.5.1 | The Unbroken Campaign

Candidate based on Trials integrated ea77ef6f2a5241e3b54459606b37e76f95d53249. Keep Champions opt-in and Legendary Warrior elevation disabled. No network schema, gameplay timeout or save format changes.

## Scope

The guest timed out after the capital revolt in NetworkMatch-4lp4mme3. That run never reached the previous Forest Camp stall. Keep both defects open pending direct reproduction. The local logs and Windows runtime were unavailable during this source pass.

* The authority sends the reliable map-exit multicast once per resolution token, including when overworld restoration retries every 250 ms. Local release still retries. Release flags now precede streaming callbacks. Cancellation before the level ever loads can settle on a ticker without waiting for a loaded-to-unloaded transition.
* Four Armies pawns request their portrait asynchronously on initial play and replication. A weak completion checks the current path, holds the texture for the pawn lifetime and requests eight seconds of mip residency. The existing synchronous getter remains available. Compact portraits recheck the pawn and use a tinted fallback while the editor compiles or the resource is absent.
* The route search uses one same-grid enemy snapshot for contact checks instead of repeated actor scans per anchor. The normal destination preview still decides legality. Compare attack positions, engagement restrictions and TotalMs against Trials on the same map. Failed route capture time includes file writing.
* The optional editor fixture selects Forest Camp at the chain order gate and restores the original list after loading. The ordinary capital and sea board rules still apply. Both logs must show the expected visible map before the third NaturalStart. This pins a map, not the previous seed, terrain blockers, roster or dice.

## Local run

Build UE 5.5.4 UHT, SkaldEditor and Skald Win64 Development. Run all automation configurations, portable C++, Python, catalog and Blueprint checks. Preserve the original local assets, saves, modifications and stash. Use disposable saves.

    python Scripts/test_network_match.py --tabletop --four-armies --art-of-war --champions --natural-revolts --tactical-artifacts --warband-chain --withdrawal --forest-chain --capture-tactical 1600x900 --timeout 4800

Use the previous local engine and rendering arguments as appropriate. Repeat with --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5. Also run a normal chain without --forest-chain. Do not extend watchdogs or force results. Capture the same original map seed and actor placement if available.

Inspect Report.json observation.return_diagnostics and observation.routes even after failure. Sample UTC links the logs. Gap measures time between game-thread driver ticks, normally about 250 ms. A large gap may include scheduling or loading delays. Unchanged inbound driver byte counts are aggregate samples, not a connection diagnosis. Correlate both logs with the original Unreal network failure, streaming events and host load. The final pulse can precede an unrecovered stall. Keep traces local.

For Champions natural tests, each peer rotates up to 16 failed planner recordings in its run directory. For a separate editor AI session pass -SkaldRouteDump=<writable-path-prefix>. Compile Tests/TrialRoute.cpp with C++17. Run the resulting executable with no arguments for regressions or pass one or more explicit .route paths to reproduce node flags, queried edge costs, preview acceptance and the exact planner result. The file is a planner trace, not a save game. A divergence means a different query sequence, damaged trace or different result. Match the last TrialRecord filename to TrialTarget and TacticalStall lines. No record is expected if the planner was never reached.

## Acceptance

1. Three natural battles complete. Count actual accepted withdrawals per side, match survivor IDs, HP, losses, artefacts and territory totals on both peers. Cold-launch the third result and verify same-process reset.
2. Inspect early and settled portraits on host and guest at 1600x900 and 2560x1080, especially RUN-01 and OME-04. Test late replication, rapid switches, missing art and teardown. Record peak GPU memory.
3. Test populated production AI separately, including engagement, allied transit, low movement, crowded bases and no legal route. Test packaged combat after a fresh cook. Preserve the 44-ability coverage register and distinguish actual use from pairing smoke tests.

Here, ten focused Python tests and the C++17 TrialRoute suite passed, including 1000 seeded boards, rejected preview replay and malformed input checks. UE compilation, real connection recovery, live recordings, renderer and packaged behavior require local validation.
