# U02.7.3 — Waiting guest camera

Base 96bf1d4d3d33ccaa4eae9b49233c09f154db22cc. Scope is the local tactical opening view. The Argoth sky-only screenshot recurred in NetworkMatch-na9f38zq despite 15 successful gameplay checkpoints. The exact runtime cause is still unconfirmed.

The controller previously treated an issued focus request as success. It now frames the visible grid provisionally or deployed fighters, respects an existing actor lock and checks the projected pivot and downward view for 0.35 seconds. It retries an invalid opening after 0.65 seconds with a maximum of three framing requests. Missing possession gets a transient local camera until the real rig takes over. Manual pan, orbit or zoom releases automatic framing. No initiative, dice, replication or campaign rules change.

## Local integration check

1. Preserve the U02.7.2 checkout and all local work. Integrate on a separate branch. Compile UHT, SkaldEditor and Skald Win64 Development in UE 5.5.4. Run all regression suites including Tests/BattleOpening.cpp. The portable tests cover readiness, retries, release and viewport bounds only.
2. Repeat the rendered Argoth tactical scenario from U02-7-2-Validation.md. Use host-first and guest-first, 1600x900 and 2560x1080, clean networking and 35 ms latency, 1% loss, 5 ms jitter. Repeat host-first at least three times. Capture both peers immediately after deployment, during initiative, before the waiting commander takes any action, during the opponent's first attack and after the first handoff.
3. Read [BattleOpening] entries per process. Compare session, pawn, view target, fighter count, pivot, rotation and screen coordinates. Check for no requests, unresolved openings or stale targets. A projected pivot cannot prove geometry rendered. Inspect the actual images for sky, missing terrain, obstructions and excessive zoom. Fail the camera check independently of gameplay checkpoint success.
4. Exercise delayed pawn arrival and delayed fighter replication. Verify temporary camera cleanup, WASD, Q/E, right drag, wheel, explicit selection, dice, free pan, withdrawal and subsequent battle entry. Check repeated HUD refreshes and fresh matches. Verify the campaign camera restores on exit.
5. Record rendering workaround use, actual interactive mouse coverage, screenshots and remaining issues separately. Update the handoff after live validation. Keep binaries, saves and captures local.
