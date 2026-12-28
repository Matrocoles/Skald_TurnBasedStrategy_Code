# U03.1 — The March of Armies

Development candidate based on d1a54abd2ed8e23ffce0e56f6501266cdf54f3d3.

## Interaction

Select an active fighter and enter normal Move. The terrain highlights distinguish the edge from quieter interior anchors. The mint route has ivory marks every inch of actual 3D travel. The gold outline uses the tabletop base radii and board axes. Check the cost and unused allowance before clicking. A confirmed Move still ends the action. A legal interruption can stop it earlier.

The host console accepts skald.MarchPace 1.5 for faster interpolation. Range 0.5 to 2.0, default 1. The value is sampled at commitment, lasts for the process and changes measured travel duration. It is not a persistent player setting. Simulated clients follow existing replicated movement.

## Scope and safety

The local field stores parents and actual fixed-point cost at legal rests. Transit through a friend never grants permission to stop there. Enabled Pendant builds a second tree when terrain matters. Ordinary routes always take priority. The snapshot includes grid identity and revision, living bodies, side, fighter profile, location, footprint, allowance, terrain treatment, contact restriction and Pendant eligibility. Keep the revision updated for future grid mutators. The landing query checks eligibility and snapshot changes again. Existing painted highlights refresh when HighlightMovement runs. A change while hovering can therefore require re-entering Move to repaint the complete area.

Move commands, reactions and AI never trust the cached route. Server search remains independent. No RPC, save format, roster, deployment or network version changes. Search collects opponents once per invocation. Trace scopes distinguish the whole-board planner from hovering. The previous 55/80 ms figures were approach samples during cooking, not baseline hover timings.

Destinations still use anchors. The outline is a projected footprint, not a translucent 3D model. The perimeter is cell-based. Continuous subcell movement needs corresponding occupancy, combat measurement and replication work. Camera fade, general AI route optimization, continuous terrain sampling and new siege maps are separate work.

## Portable results

C++17 GCC with warnings as errors and undefined behaviour sanitizer passed LivingRoute and MarchField. Across 500 synthetic boards, 40,500 destinations agreed with fresh searches, 11,711 legal and 1,582 Pendant-only. Checked exact route order, costs, reachability, contact stops, friendly transit, ordinary priority and corrupt parent rejection. This uses the production search and field templates on synthetic four-neighbour graphs. It does not execute Unreal components.

## UE 5.5.4 local validation

1. Preserve in-progress U03.0 runs and their evidence. Wait for those processes to finish before rebuilding. Use bundled UBT if Build.bat is empty. Run UHT, both Win64 Development targets, all previous suites plus Tests/MarchField.cpp and the Blueprint checks.
2. Enable skald.VerifyMarch 1 on each peer for a correctness pass. Hover legal and blocked anchors on both normal and difficult terrain. Verify round and oval bases, elevation, narrow corners, contact, friendly transit, ordinary and Pendant-only movement, Iron Hedge, double clicks, rotation, zoom, ability switching, death, movement, fresh activation and battle travel. Check logs for [MarchMismatch]. Confirm actual hover input during this check. Command-only tests bypass the HUD.
3. Set skald.VerifyMarch 0 before profiling. Capture Unreal Insights CPU traces with no cook active. Compare Skald_MarchBuild, Skald_MarchHover, Skald_MarchSnapshot, Skald_MarchSearch and Skald_Approach separately. Measure total frame time including Slate paint and simulated proxy playback. Check that sweeping stable reachable cells does not repeatedly enter MarchBuild or MarchSearch. Compare median and p95 on matched maps and rosters. Verify movement at 0.5, 1 and 1.5, then restore 1.
4. Render host and guest at 1600x900 and reversed 2560x1080 with 35 ms latency, 1 percent loss and 5 ms jitter. Inspect landing ring registration, ruler ticks, edge contrast, cancellation and camera motion. Exercise packaged tactical combat using isolated staging. Verify the Forest Camp chain through withdrawal reconciliation, cold restore and fresh setup with unchanged watchdogs. Record incomplete scenarios explicitly.
