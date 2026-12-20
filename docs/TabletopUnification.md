# Skald tabletop unification

The comparison baseline is the v2.4 tabletop set through amendment 105, Volume II and the revision 02 atlas. The pre-change GitHub checkpoint is `codex/skald-pre-unification` at `6ccccca`. This branch begins with fresh two-player Total War setup. Existing campaigns and larger lobbies keep their previous opening.

## Opening rules and implementation

| Reference | Implemented in C++ | Remaining checks or differences |
| --- | --- | --- |
| OT-ATLAS-ADJ | 42 named territories, six realms and 84 typed links. Actor IDs stay intact. | Confirm the local map table and visual positions. The 10 ordinary sea links still behave like ordinary neighbours. The delayed Frayton–Killbrooke crossing is excluded from immediate movement. |
| OT-3-1 | The server shuffles six capital cards and 36 other cards separately. Each side gets three capitals and 18 other territories. | Verify both clients display the same ownership and capital markers. |
| OT-3-2 | Place one regular on each holding. Roll one D6 per player, reroll ties and let the winner choose the first deployer. Alternate batches of one to five until both reserves of 69 are exhausted. | Each confirmation puts the whole batch on one owned territory. Smaller batches pass priority. The AI chooses itself and prioritizes exposed or lightly held sites. |
| OT-3-2 and OT-2-2 | Add ten immobile points per starting capital. Before campaign income, each player has 90 regular and 30 garrison points. After setup the first ten points at a capital count as garrison. Other territories keep one point behind. | This represents immediate local refill only. Future reinforcement debt, Legendary Warriors, siege casualties and retreat rules need separate work. |
| OT-3-3 | Run a second independent D6 contest. The winner chooses who takes the first campaign turn. | The existing turn manager takes over with legacy reinforcement and resources. Fates deck setup and draw timing are pending. |

## Local acceptance test

1. Build SkaldEditor Win64 Development. Start a fresh match with one human and one AI, then repeat with two humans on a listen server. The GameMode option **Use Tabletop Duel** defaults on. Disable it to compare the previous opening.
2. Verify all 42 territory names and distinct IDs. If validation stops setup, search the Unreal log for `Total War atlas mismatch`. Use **Tabletop Territory Aliases** in GameMode defaults for spelling differences, with the local name as key and printed name as value. Missing or extra sites need a table correction.
3. Check the six capitals are Howling Veil, Achre, Sugira, Volcridge, Dawnmere and Revel. Confirm 21 territories and 69 unplaced regular points per player.
4. Test ties and both choices in both contests. Verify the loser waits, only the chosen player can place, and submitting six or clicking an opposing territory changes nothing. Revisit one territory beyond ten points. Place a smaller batch and ensure the other side can finish after one reserve runs out.
5. Confirm each capital gains ten once. Check both clients agree on the chosen opener. Try moving eleven points out of a capital holding twenty. Only ten should be available. A capital holding nine should offer zero. Check this again after a battle return and a completed-opening save/load.
6. Quit during deployment and start a fresh game. Mid-opening saves and reconnects are unsupported. A disconnect during setup requires a restart. Check a larger match and a legacy save separately.

The portable test uses the production atlas and rule helpers and models randomized openings. It does not execute Unreal replication, assets or UI.

```sh
g++ -std=c++17 -Wall -Wextra -pedantic Tests/TotalWarOpening.cpp -o /tmp/skald-opening
/tmp/skald-opening
```

## Next milestones

1. Implement Fates initialization, first-round exceptions, revolts, artifact cash-in, realm income and garrison shortfalls. Test one complete round with both player orders.
2. Reconcile attack eligibility, bridges, ships, delayed sea voyages, sieges, retreat and occupation with Volume II. Test travel and save continuity.
3. Map the four tabletop factions and 44 fighter profiles from Volume III. Verify point costs, restrictions, abilities and roster selection.
4. Align grid battles with Volume I, including priority, activations, reactions, damage, recovery and cost-based casualties. Test one battle from commitment to campaign return.
5. Unify the three end-of-turn actions, artifacts, victory conditions and AI decisions. Validate a complete match on host and client.
