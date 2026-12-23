# U02.7.1 — Retreat, defeat and survival

Development checkpoint based on 6c7542f3fe4fd0f7d537734afe9e574c7ec467f1. Local UE compilation and live integration are pending. Follow Volume II §§7.4–7.7, 8, 9.4 and 11 and Volume I §9.

## Playing the change

In Prepare for Battle, a defender can cycle Battle exit before Ready. The existing Retreat button still orders an immediate pre-battle evacuation. The default in-battle destination has the greatest available capacity, breaking ties by territory ID. Server authority restricts selection to offered destinations. A legal exit does not force withdrawal.

During activation move to an edge, disengaging first if necessary. Withdraw spends one action and removes the entire fighter. The exit button shares the Activate slot. A defender's route and remaining capacity appear in the command hint. A carrier at or below one quarter HP under AI control can withdraw from an edge when another ally remains. This is an initial heuristic.

Battle reports show returning troop points, destinations and captured artifacts. Warbands records individual attacker outcomes. Only battlefield survivors can occupy. Withdrawals are subtracted from losses once. Ordinary returning attackers remain locked to their profiles, with individual recovery. Returning ocean troops are represented by the fleet, not a second land roster. The previous turn's ordinary roster expires before attrition. Escort allocation uses the existing automatic salvage preference.

## Local integration and acceptance

1. Protect local content, settings, saves and stashes. Compile UHT, SkaldEditor and Skald Win64 Development on UE 5.5.4. Compile the Blueprint suite and run all Unreal, portable and Python regressions. Include Skald.Campaign.Warband.RecoveryAndMarch. Review all warnings against U02.7.
2. Extend the existing network driver with real activation commands, route selection through the widget and server rejection checks. Run normal and reversed initiative with 35 ms latency, 1% loss and 5 ms jitter. Compare points, GUIDs, HP, inventory and routes across peers. The server logs [Withdrawal]. Use rendered DX12 offscreen if NullRHI stalls and record failures.
3. Exercise all four edges and multi-cell footprints, no action, missing route, invalid or repeated RPC, inactive or enemy pawn, moving, pending attack, engagement, failed and successful Disengage. Confirm no exit after spending the last action. Check no orphan roster, occupied cell, AI timer or duplicate activation.
4. Select a non-default destination. Exclude ocean and enemy sites. Test 18 points withdrawn on one boat, reject a 3-point fighter and accept a 2-point fighter. Prevent external capital defence, immobile garrisons, revolutionary attackers and neutral defenders from leaving. Allow regular capital revolt defenders where legal.
5. Resolve a 12-point attack with four occupying, five returned and three lost. Repeat with all survivors withdrawn and no conquest. Check duplicate profiles, active and dropped kits, enemy pickups, D10, Field Physicians, next attack, failed capital lock, save and cold relaunch. Verify pre-existing reserve points cannot be marched as replacements.
6. Withdraw from an ocean landing after a casualty. Check reversed endpoints, no instant credit at origin, next-turn attrition exactly once, adequate boats, equipment conservation, artifact custody, save/relaunch and a hostile return. Exercise ordinary ferry reuse separately.
7. Repeat prior consecutive conquests and start a fresh match. Capture host/client at 1600×900 and 2560×1080 including the third ability, exits, Warbands, battle results and illustrated Fates. Update HANDOFF and publish diagnostic text with passing and failing evidence.

## Limits

Full two-phase physical sieges, automatic round-ten repulsion, player-selected equipment evacuation, independent concurrent fleets and AI path planning to a distant edge remain open. Knockdown uses the KnockedDown actor tag pending a canonical status integration. Pre-battle partial roster selection is separate. Defender returns are healed campaign points. Persistent Legendary Warriors remain future work. Report UI does not show individual defender portraits or a full machine inventory. No new binary assets.

Portable GCC C++17 warnings-as-errors and UBSan passed for CampaignWithdrawal and CampaignWarband, including 184,000 selection comparisons. These checks do not exercise engine replication or widgets.
