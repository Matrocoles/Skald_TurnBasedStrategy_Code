# U02.5 • Voyages and Auto Deploy

Candidate from U02.4.1 befe2cab90cce050d54a7ac920aeee2e3ea2243c. The following changes target Volume II v2.4, sections 4, 7 and 9.4. Unreal validation is pending.

## Player flow

- Auto Deploy during opening hands the remaining reserve to the existing computer placement heuristic. Alternating batches retain their normal size and turn order. The opt-in expires at completion. Reinforcement Auto Deploy is a separate one-click grant to eligible capitals, with garrison deficits first. Ending the phase remains a player choice.
- Open Voyages during Attack or End Actions. Cycle through your routes and choose points. Ordinary ferries stay stationed by default. Friendly baggage can include escorted boats. The server checks each hop of a friendly path. A single passage carries up to 20 points per boat. Scuttling takes confirmation and spends no action.
- Frayton and Killbrooke use a separate ocean order. Attacks take the minimum fleet and all local artifacts. Friendly departures use the baggage picker and cost one Fortification. Embarked points and equipment leave the origin immediately. A server D10 at the next own opening precedes revolts. Surviving forces arrive during Attack against the current controller. Empty neutral holdings permit occupation. At-sea relics are excluded from discovery.

## Implementation choices and limits

- One ocean fleet per seat. Capacity is reserved automatically. Excess cargo losses prioritize minimum boats, one ladder and then stock order. Player-directed jettison and additional concurrent fleets remain open.
- Stationary ferries serve ordinary assaults. Independent attack baggage selection, mid-route pickup and delivery, cumulative whole-fighter tactical retreats and failed landing return with tactical survivors need further work. Current combat resolves occupation, a hold or mutual destruction. The insufficient siege return guard is defensive because neither ocean endpoint is a printed capital.
- Harbour lookup uses the Harbour key in the existing map overrides or a Harbour entry in BattleMaps. Assign an actual board locally. The normal map remains a fallback. No new map binary is included.
- D10 uses a server roll and result notification. Animated synchronized D10, live Fate effects, persistent named warriors and fully strategic AI fleet logistics are pending. The AI can construct boats, escort them on suitable moves and evaluate hostile sailings.
- The chart marks endpoints on the overview. Review the original gold ship motif, tray spacing and controller interaction in a rendered build.

## Test evidence and next checks

Portable g++ C++17 warnings-as-errors passed 8 suites including 84 bidirectional Atlas edges, 1080 capacity combinations and 1200 attrition and salvage combinations. Python unittest discovery passed 17 tests. No UE execution here.

1. Preserve local work. Build UE 5.5.4 SkaldEditor Win64 Development and run all automation including Skald.Campaign.Maritime.Save and Skald.Campaign.Maritime.Authority. Compile affected Blueprints.
2. Run Scripts/test_network_match.py with existing paths and --tabletop --auto-deploy, then add --reverse-choices and the previous emulation settings. Both players should place five manually then delegate 64. Verify garrisons, manual-only play, rejected stale or out-of-turn orders and fresh match reset. Rerun campaign, Engineering, artifacts and natural revolts without the flag.
3. Test both directions at 20 and 21 points. Check that a missing boat on any leg blocks that path and that an alternate friendly land path still works. Verify escort locks, scuttling and duplicate requests.
4. Save and relaunch with a fleet at sea and again after attrition. Check exactly one D10 per fleet, custody, elimination, changed ownership at either endpoint, defender withdrawal, a populated neutral and an actual battle return. Compare both peers and the next artifact-free battle. Record separate live evidence before claiming parity.
5. Inspect host and client at 1600×900 and 2560×1080. Check tooltip, manual-to-auto switch, long names, cargo confirmation and landing messages. Keep screenshots, saves and generated assets local.


## Local integration results

See [U02.5 validation](U02-5-Validation.md) for the executed build, regressions, rendered UI, maritime conquest, persistence and remaining discrepancies.
