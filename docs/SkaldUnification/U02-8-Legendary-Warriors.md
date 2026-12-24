# U02.8 — Legendary Warriors

Source milestone based on 0b1e36cf9f3b7ddeb15a4debb8b88a17aab7becd. This is a partial implementation for integration, not gameplay certification. Preserve the U02.7.3 camera corrections.

## Authority and timing

Volume I TT-15-1, Volume II OT-11-5 and Volume III amendments 103–105 govern this work. Titles are cosmetic. All 44 printed profiles qualify. Never change a profile, create a paid hero unit, grant troop points, heal on elevation or activate an ability because of a title. Player fighters can earn credit against neutral and revolutionary enemies. The latter cannot earn persistent records.

| Title | Evidence from one completed battle |
|---|---|
| The Bloodhand | Three personal kills |
| The Beastslayer | One personal Beast kill |
| The Deathless | Own victory with one HP before healing |
| The Relic Hunter | Personal kill and an artifact from that victim actually assigned to the killer at settlement |
| The Legendslayer | Personal kill of a pre-existing Legend |
| The Conqueror | Three personal kills across an external capital siege |
| The Defiant | Victory against at least double the original deployed printed cost |
| The Sentinel | Two legal reaction kills |

## What runs

The battle manager collects final ordinary attack kills once per enemy actor, snapshots victim equipment, records defender exit HP and resolves qualifying titles for both sides. The turn manager copies the reports and displays a per-owner summary. The Warbands last-battle view shows the attacking fighter's qualifying titles. These are deed notices only. Existing camera and combat stats are unchanged.

CampaignLegends.h provides a portable rule implementation. SkaldTypes.h includes reflected records and a per-owner decision API. ResolveDeeds uses the server's candidate rows and a matching one-use session. Only identities and chosen names are choices. Empty selections decline optional elevations. The method settles existing deaths first, then allocates available L1–L5 markers. Archived names and identities stay distinct. Save validation checks the record structure, fleet references and holding budgets. No active records are created on setup. The shipped slice does not open live decisions, replace roster allocation or move markers automatically.

## Required integration work before enabling elevation

1. Trace every production resolution path, including premature end and travel. Carry both reports into the authoritative settlement. Use explicit canonical mappings for KIN-09, IRN-09, RUN-09 and OME-09. The initial adapter accepts those IDs and an explicit Beast actor tag. Verify aliases against the local data tables. Never classify by cost. Call RecordPersonalKill at each other qualifying authoritative damage source with the actual cause. Exclude assists, artillery, structures and hazards. Preserve original costs and tallies across siege phases. Do not finalize at an intermediate phase.
2. Assign identities from declared residents on both sides at spawn. Fill ordinary points only after mandatory defenders and the selected attacking Legends are reserved. Keep uncommitted Legends at origin. Prevent replacing, duplicating or splitting any resident, including duplicate-class fighters. Carry guard/regular and fleet locations in the settled rows. Use the active fleet destination as its key while the one-fleet limitation applies. A return changes that key. Handle surrender, elimination and neutral takeover.
3. Use CanSend and TransferMarkers within the existing validated movement transaction for marches, occupation, fortification, retreats and sea voyages. Revalidate masks, ownership, locks, capacity and routes server-side. Resolve garrison displacement using AssignLegendGuard and actual regular/guard totals. Preserve the guard assignment on every later battle. Apply sea attrition through Attrition instead of subtracting the loss a second time. Ask the owner to choose only if unreserved points are insufficient. No marker may grant troops. Test cancellation and stale commands.
4. After immediate carrier assignments and pool reconciliation, freeze both sides' rows at exit/final HP. Re-evaluate Relic Hunter against the individual carrier. Open DeedWindow and DeedCandidates only on legitimate seats before recovery dice, never from the historical report. Pass a sanitized list of FSkaldLegendChoice to ResolveDeeds on the owning server seat. Do not trust client masks, faction, cost, eligibility or locations. Gate recovery, further orders and AI progression until decisions finish. Clear the session even if all candidates are declined. Restore pending decisions safely. Test player and AI, disconnect, duplicate and opposing-client submissions.
5. Add an accessible naming panel with existing fighter portraits, available markers, costs, titles, confirm and decline. Show records and fallen history from the campaign seat. Include defender and withdrawn survivors. Use the existing medieval frame. Check long names, four-seat ownership and controller focus. Provide AI choices through the same legal server path. Use an explicit documented AI preference, never auto-promote a human.
6. Exercise UHT, both Win64 Development targets, Blueprint compilation, all existing suites plus Skald.Campaign.LegendaryWarriors.Records and Tests/LegendaryWarriors.cpp. Test save/relaunch, repeated engagements, matching profiles, end-turn release, archival, same-battle slot reuse and fresh matches. Inspect 1600×900 and 2560×1080 host/guest in both initiative orders with clean networking and 35 ms latency, 1% loss and 5 ms jitter. Compare each peer's identities, titles and army budgets after every transition. Preserve local content and publish only source and text reports on a separate integrated branch.

## Evidence

The portable test compiled and passed here under GCC C++17 with warnings as errors and undefined-behavior checks. The Unreal automation fixture and actual UE 5.5.4 builds require local validation. No new binary assets accompany this branch.
