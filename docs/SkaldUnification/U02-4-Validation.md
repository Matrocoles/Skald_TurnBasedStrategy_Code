# U02.4 | Artifact integration validation

21 December 2026. UE 5.5.4 source engine, SkaldEditor Win64 Development. Incoming commit `c55088bfa9585ee32e0ff1e64156fa41dc4871d1` is a direct descendant of the tested U02.3 checkpoint `18be3bc9d33be1e945fd0fea095aa575817c7528`. Local binary assets, configuration and stash were retained. All results use the local project content.

## Rules and implementation

Volume II §10 and its waiting-period clarifications govern artifact discovery, custody and capital offerings. Noncapital searches require five or more points and share the three end-turn actions. Discovered items are unique, duplicates and exhausted rarity results are rerolled, and successful discovery closes the holding's search allowance until ownership changes. Discovery and arrival locks prevent same-turn transport or relay. A major offering adds five troops at the owning capital and a lesser adds three after revolts, before normal income. Retirement permanently removes the item from discovery. The King’s Ransom modifier depends on future Fate integration. No tactical bonuses or fighter carrier assignment are enabled by this increment.

## Corrections and test additions

- `Source/Skald/UI/OverviewHUD.cpp` corrects shadowed `Heading` (MSVC C4456), singular action/search labels, separate equipment and artifact cargo counts, and the empty action tray during offerings.
- `Source/Skald/ArtifactCatalogue.h` corrects the singular reroll recap.
- `Source/Skald/CampaignArtifacts.cpp` routes search outcomes and unavailable requests through the existing compact status channel, preserving authoritative search rolls and the approved rules.
- `Source/Skald/Tests/CampaignArtifactsTest.cpp` checks that conquest and neutral conversion preserve held and retired items while resetting search allowance.
- `Source/Skald/Tests/NetworkMatchDriver.cpp` and `Scripts/test_network_match.py` add rendered Reliquary interaction through the existing widget handlers, screenshot verification and a disposable standalone fixture derived from a real campaign snapshot.
- `Scripts/test_artifact_standalone.py` launches independent DX12 offscreen sessions for delivery, restoration and capital offering. The fixture converts the rival to AI, advances the saved campaign turn and selects an eligible field-to-capital route. The offering scenario starts from a controlled next-opening snapshot. Neither fixture changes production rules or claims a naturally completed intervening AI turn.

## Executed results

| Check | Result | Evidence |
|---|---|---|
| Initial editor compile | C4456, fixed | `NetworkMatch-ufsb4_hk/Build.log` |
| UHT and corrected editor build | Passed | `NetworkMatch-ivmxxspn` |
| Final editor build and Unreal automation | 81 passed, zero failed or skipped | `NetworkMatch-lp206v6_` |
| Portable C++ | Six suites passed | Campaign turn, revolt, income, opening, Engineering, artifacts (1,024 masks) |
| Python | 15 passed | `python -B -m unittest discover -s Tests -p 'test_*.py'` |
| Normal artifacts | Passed | [Report](Diagnostics/U024-NetworkMatch-2gij3iiu-Report.json) |
| Reversed artifacts, 35 ms lag, 1% loss, 5 ms jitter | Passed | [Report](Diagnostics/U024-NetworkMatch-s5lr50cf-Report.json) |
| Engineering and two-round campaign | Passed | [Report](Diagnostics/U024-NetworkMatch-vyl_1zwf-Report.json) |
| Final rendered Engineering regression (1600×900) | Passed, including construction/navigation and baggage widget confirmation | [Report](Diagnostics/U024-NetworkMatch-fofsfoa6-Report.json) |
| Natural revolt and populated neutral conquest | Passed, 61 matching rolls | [Report](Diagnostics/U024-NetworkMatch-51tcjfa3-Report.json) |
| Blueprint compilation | 17 in memory, including Save/Load, zero commandlet errors/warnings | `U024-BlueprintsFinal.log` |
| Rendered Reliquary (1600×900) | Passed on both peers, three captures per peer | `NetworkMatch-_rixl68b` |
| Rendered Reliquary (2560×1080) | Passed on both peers with reversed choices and network emulation | `NetworkMatch-rh41lv9a` |
| Standalone delivery, save, relaunch and offering (1600×900) | Passed all three independent processes, exit 0 | [Report](Diagnostics/U024-ArtifactStandalone-t0av1q5m-Report.json) |
| Standalone delivery, save, relaunch and offering (2560×1080) | Passed all three independent processes, exit 0 | [Report](Diagnostics/U024-ArtifactStandalone-yz7m3h9f-Report.json) |

The natural scenario completed both tactical encounters in 965 seconds. The intermediate build encountered a DLL lock while those test processes were still active. Source compilation succeeded and linking was retried after the natural scenario ended. Earlier headless and Engineering regression runs used the first successful U02.4 build. Later source changes were limited to presentation and development tests. The complete suite was rerun after the final changes.

The controlled artifact authority test covers illegal/stale/duplicate searches, miss then discovery, discovery lock, future delivery, arrival lock, no automatic payout, invalid offerings, exactly one payout, permanent retirement and preserved custody. The save fixture validates saved order history, duplicate retired rejection, invalid die rejection, schema compatibility, eligibility and locked cargo. Network tests use real RPCs with explicit development-only fixture dice to exercise two misses, two distinct discoveries and the duplicate reroll. Both seats completed two campaign rounds with matching final item inventory and troop accounting. Authentic tactical dice remain in use in the natural revolt scenario.

Both final standalone executions passed all three independent launches and confirmed six normal process exits. Visual inspection covered populated Reliquary, baggage and selection/offer confirmation at both resolutions. The final baggage labels separately show artifact and equipment cargo, and the offering screen no longer displays an empty action tray. The native UI uses the existing medieval fantasy frames and readable selected-button labels. Native widget handlers were exercised programmatically in real rendered offscreen game sessions. No Blueprint asset modification is required for the existing native interface; physical input and a separate-machine session are independent manual checks.

## Remaining certification

The underlying artifact rules use stack custody until persistent named tactical rosters are implemented. Physical model assignment, fighter bonuses, tactical drops, pickups and recovery, maritime loss, Fate interactions, packaged and separate-machine certification remain open. Complete-match victory from ordinary setup and saved-match victory remain separate certification gates. The standalone scenario uses the same save library and map restoration path as the player UI, with isolated test slots and controlled next-opening state. Physical mouse interactions, a natural intervening AI turn between delivery and offering, and live network artifact capture and offerings require additional testing. Screenshots and test save slots remain local.

## Reproduction

Run `python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --artifacts --capture-council 1600x900 --timeout 300` and repeat with `2560x1080 --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5`. Use the generated report directory name with `python -B Scripts/test_artifact_standalone.py --engine-root D:/UE5.5.4 --fixture NetworkMatch-... --resolution 1600x900` (or `2560x1080`). The latter performs three independent processes. First it loads a controlled round-three fixture, opens the council, loads and confirms a delivery through the actual baggage widget, saves through native snapshot/library functions and exits. The second process restores the saved file and checks all 42 holdings, armies, ownership, relic custody, retirement, exhaustion, active phase and cargo lock before exiting. The third process restores a controlled round-four offering checkpoint, selects and surrenders via the UI, verifies the exact capital award and entry to Reinforcement, and exits. The first two attempts timed out after the test submitted a movement before the native council had initialized. Waiting for actual council inspection and closure resolved the fixture timing issue. Normal gameplay commands remain subject to server validation.
