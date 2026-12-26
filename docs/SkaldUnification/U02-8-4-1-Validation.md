# U02.8.4.1 Champions of Skald validation

The integration starts at `80e796f5d2bd43ce9a7c109694ee8e2183e3aa0e`, verified as a direct child of `6cf40f6c76942097cf0ee475b610966e27100073`. Test both seats with `-SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions`. Use isolated pilot saves. Legendary Warrior elevation remains disabled.

## Rules and regression

Volume I §§4.2 and 10–10.9 and the standardized Volume III unique descriptions govern this pilot. All 44 generated ability bodies were matched against the supplied Volume III text, and the Unreal fixture covers all 44 profiles. The flagged fixture checks legacy active and passive definitions are cleared. Individual unique ability effects remain previews.

The expanded `Skald.FourArmies.ChampionFramework` test exercises a battle-wide First Blood across sides, lethal enemy damage, repeated profiles, final dice, an added miss defeating Precision, Mage eligibility and printed range, prevention, missed attacks, failed cover, Friendly Fire, pending publication, capital-objective eligibility, usage windows and Fate state. It drives the shared evaluator. Live dispatch currently covers basic measured full attacks. Hold the Line still needs authoritative siege objective surfaces and round hooks, and Blood Moon and Ancestral Awakening still need their live selection and timing hooks. Reactions, Charge, split Frenzy and direct artillery need separate dispatch coverage. Unlocking records a mask without granting an action or refreshing usage.

| Check | Result |
| --- | --- |
| UE 5.5.4 UHT, SkaldEditor and Skald Win64 Development | Passed. Local logs under `Saved/Diagnostics/U02841`. XGE ran in standalone mode. |
| Default Unreal | 97 passed, zero failed or skipped, `NetworkMatch-iq_eqpri` |
| Measured without Champions | Four passed, zero failed or skipped, `NetworkMatch-13o9k5ee` |
| Measured with Champions | Four passed, zero failed or skipped, `NetworkMatch-xmrtub6r` |
| Portable MSVC C++17 with `/W4 /WX` | 19 passed |
| Python and catalog generation | 18 discovery tests passed. All three generator checks passed. |
| Blueprint commandlet | Checked 19 Blueprint assets in memory without resaving. Unreal reported zero commandlet errors and warnings. Some individual statuses are unavailable through the Python API. |

After the battle-slot change, the default, measured and Champions groups reran with the same counts in `NetworkMatch-_9rdmbvx`, `NetworkMatch-ugtbf78l` and `NetworkMatch-dhhw02uk` respectively. Both targets rebuilt after the presentation polish. The Champions group then passed all four tests again in `NetworkMatch-vpmrgbb8`.

## Live combat and visuals

Authority and remote replication logs include the canonical profile, faction, battle slot, side and earned mask. Keep comparisons within a single engagement because battle slots are reused. Live rendered smoke drives a controlled attack and campaign return. It provides physical dice and presentation evidence separately from deterministic evaluator tests.

The 1600×900 Kingsworn/Ironfist run `NetworkMatch-g9m3phi9` passed lobby through tactical combat and campaign return. Host and guest both showed `KIN-01` mask 33 (First Blood and Precision) and `IRN-01` mask 8 (Survive the Blow). Both rendered the Shield Wall unlock banner alongside the hit result. Foreground terrain still obscured one miniature in a closeup. The capture did not open or scroll the friendly and enemy ability sheets.

The 2560×1080 reversed Kingsworn/Ironfist run `NetworkMatch-qdt4w_rw` passed with 35 ms latency, 1% loss and 5 ms jitter. The final masks matched (`KIN-01` 8, `IRN-01` 5). The launcher now compares the last published mask for each observed fighter instance in single-engagement Champions camera runs. It ignores legal intermediate replication coalescing.

Runebound/Omenwood passed at 1600×900 (`NetworkMatch-gcn9cc6m`, `RUN-01` mask 8 and `OME-01` mask 1) and at 2560×1080 with reversed choices and the same emulation (`NetworkMatch-x3j9z4ox`, `OME-01` mask 37). The observed masks agreed on both peers. The ultrawide frames showed the critical result and unlocked label on both sides. A long selection hint clipped in one shot, and foreground rocks obscured the fighters in several views. Full sheet interaction and clipping remain open. The widescreen and ultrawide montages are local under `Saved/Diagnostics/U02841`.

`NetworkMatch-ad93vaog` and the emulated ultrawide `NetworkMatch-199pp_tm` passed with the new positive, distinct roster slots and captured the friendly and enemy inspection sheets on both seats. The sheets displayed the names, lock labels and preview text. The Runebound/Omenwood shots showed checkerboard portrait placeholders, while the Kingsworn/Ironfist portraits rendered. The cause of the placeholder images remains unverified. The initial captures showed clipped damage captions. The activation hint and those captions were shortened, and the Champions rules panel now displays its scrollbar. Full manual scroll and input review remains open.

The final 1600×900 replay `NetworkMatch-wg6k3pp8` and emulated 2560×1080 replay `NetworkMatch-lhhwyj_x` passed with matching award masks. Both resolutions showed the short damage labels and visible scrollbar on both inspection sheets. Runebound and Omenwood portraits rendered in the final ultrawide pass. Full-resolution captures and local montages are retained with the diagnostics.

The separate measured-only rendered run `NetworkMatch-7vc0p7n5` resolved two physical attacks but exceeded its execution budget before campaign return. Both peers logged texture compilation and long tick intervals. No crash or gameplay deadlock was established from that capture. The headless measured-only retry `NetworkMatch-q2q3axvd` passed tactical combat and synchronized campaign return in 94 seconds.

A Champions host rejected the measured-only peer with `OutdatedClient`. Actual protocol checksums were 3003239050 and 884175613 respectively. The loopback handshake logs are `Saved/Diagnostics/U02841/MismatchHost.log` and `MismatchGuest.log`.

Two packaged DX12 lobby startup and quit cycles passed using the U02.8.3.1 cook and a separate local stage of the final Champions executable (`NetworkMatch-ahxf8bxy`, PIDs 20024 and 9768, both exit 0). This is staged-content smoke coverage. The package did not play a tactical engagement.

## Remaining validation

The natural reversed replay `NetworkMatch-zir6eh7u` passed in 61 minutes. It returned from a capital revolt with five attacking and two defending casualties and a populated neutral conquest with no attacking casualties and three defending casualties. Both peers agreed on 109 and 49 dice outcomes respectively. In the next engagement, each side withdrew a one-point fighter. The earlier duplicate delegate ensure did not recur. The third battle ran through a prolonged approach before attack contact returned and the battle finished naturally. The report verified 96 common dice outcomes, three permanent attacker losses, 11 recovery rows, and seven occupying points at territory 1. The attacker returned to territory 3 with its original identity and HP. The defender refuge was territory 43. The earlier trace also exposed a diagnostic collision in relic-free engagements, where every battle slot was zero. Champions now assigns unique roster slots before initiative in those engagements.

Cold save, relaunch and same-process fresh-match manual deployment passed on the neutral-conquest fixture (`FourArmies-9ey85dzt`) and the later withdrawal fixture (`FourArmies-gcpn6rch`). The first archive contained 12 fighters and 12 recovery rows, with matching custody and Fate state. The relaunch launcher now requires the source report's combat flags and checks the selected fixture type before loading it. Both fixtures used new isolated slots.

Keep the pilot opt-in. Dense mixed-base placements, live withdrawal on all four edges, populated production AI pathfinding, rendered multiple-blocker Friendly Fire and packaged tactical combat need dedicated validation. The third battle's approach time warrants further pathfinding investigation. The portable eligibility cases cover rules independently of the live siege and Fate integrations. The Measured Battlefield report retains the prior staged map evidence.
