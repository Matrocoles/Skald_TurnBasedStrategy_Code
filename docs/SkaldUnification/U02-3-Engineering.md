# U02.3 • Engineering and the War Council

The source baseline is a7868d8cde0fd8c27ab0eca45339e4eb3cec58df. The design follows the canonical registry for Volume II §§4, 7 and 9. Unreal compilation and multiplayer runs remain pending on the Windows integration machine.

## Campaign flow

During End-of-Turn Actions, open War Council to inspect the selected holding, cycle through capitals and equipment stores, and choose an order. Confirm consumes one of three shared actions at an owned capital. A capital can issue only one order per turn. The server checks the active controller, phase, transition state, owner, available actions, input equipment and local limits before changing anything. No resources or troops are charged. The separate legacy resource command is retained for older campaigns.

The inventory follows the territory through changes of ownership, snapshots, battle return and save restoration. Schema 3 adds stores and cargo history. Existing saves without stores load with empty inventories. The old single siege ID has no automatic conversion.

| Slot | Inventory | Rule |
|---|---|---|
| 0 | Full ladder set | Three ladders, one escort |
| 1 | Ram | Two per assault |
| 2 | Tower | No stock cap imposed by the rules |
| 3 | Mobile trebuchet | Three per assault |
| 4 | Boat | Capacity of 20 points in the future sailing system |
| 5, 6 | Recovered ladder sets | Two or one actual ladders, one escort |
| 7 | Defensive trebuchet | Two per capital |
| 8 | Ballista | Three per capital |
| 9 | Reinforced gate | One per capital |

Slots are stable save identifiers. Commands 10 and 11 convert a trebuchet in either direction. Recovered sets cannot be built directly. Equipment is counted by kind and condition. Identical tokens are interchangeable.

Fortify normally. If the source has movable stores, choose baggage after the troop quantity. Choose Move with zero tokens to send only troops. One mobile point escorts one token. Both are available immediately after construction, subject to previous movement. Troops stay part of the army. Arrivals cannot move again that turn. Conversion at a receiving capital can consume a newly arrived mobile trebuchet.

## Scope and decisions

- Current transport covers source and destination along existing friendly routes. Intermediate pickups and drops, ship capacity enforcement and ocean travel are pending.
- A tabletop capital assault requires 20 mobile points and an actual ladder. The smallest surviving ladder set is committed automatically. It remains at the source during preparation and transfers to the siege site at resolution. Empty neutral capitals receive it on occupation. Capital revolts are exempt.
- The existing grid battle has no individual siege machine simulation. This milestone assumes the committed ladder set survives intact at the site. Player-selected assault trains, per-assault machine limits, damage, destruction, capture after voluntary withdrawal and partial recovery await tactical siege integration. Fixed defences are stored without new combat bonuses.
- AI priorities are initial ladder supply, gate reinforcement and transporting available ladders with a normal fortification. Fate bonuses and Artifact Search remain separate milestones.

## Integration checklist

Use local UE 5.5.4 and the existing developer content. Preserve local work. Run all five portable C++ suites and Python discovery, then run these from the repository root.

    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --build --rules-only --timeout 300
    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --campaign-turns
    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --engineering --timeout 300
    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --engineering --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 300
    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --natural-revolts

The Engineering scenario retains round-one movement checks. In round two each player builds ladders, escorts them to a friendly regular neighbour and reinforces another capital. Invalid orders, duplicate construction and a second transfer of the same cargo must fail. Both peers must agree on the final locations and reconcile troop totals. The scenario needs a supplied capital with an adjacent friendly non-capital with a mobile point. Retain logs if a particular deal cannot provide one.

Compile affected Blueprints. Manually inspect both seats at 16:9 and ultrawide. Verify order reasons, turn changes, cancellation, zero cargo, conversion, and no HUD clicks passing through the dialog. Save after construction and after transport to separate disposable slots. Relaunch and check stock, action count and movement locks. Exercise 19 versus 20 points with and without ladders, neutral occupation and an external siege return. Verify the last-capital rule and existing revolt scenarios. Keep local screenshots out of Git LFS.

## Windows integration evidence

See [U02.3 validation](U02-3-Validation.md) for executed build, automation, rendered War Council and multiplayer results, corrections and outstanding discrepancies.
