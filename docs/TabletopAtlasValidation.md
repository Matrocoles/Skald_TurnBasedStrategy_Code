# Territory atlas validation

Exported /Game/DataTables/TerritoriesDataTable using Unreal Editor Python commandlet. Raw JSON and export log are in Saved/Diagnostics/TabletopUnificationMerge.

- 43 existing rows, 42 canonical cards; all 42 mapped uniquely after spelling normalization.
- Extra: Spring Isle.
- Capital flags: 42/42 match.
- Atlas links 84 ({'Land': 71, 'Sea': 10, 'Ocean': 1, 'Bridge': 2}); existing valid undirected links 100.
- Matching links 71; missing 13; extra 29.

## Names and realm membership

| ID | Existing name | Atlas name | Legacy realm | Atlas realm |
|---|---|---|---|---|
| 43 | HowlingViel | Howling Veil | 0 | 1 |
| 12 | Erif | Erif | 2 | 2 |
| 14 | Frayton | Frayton | 0 | 2 |
| 18 | Sugiria | Sugira | 2 | 3 |
| 37 | Timber Rock | Timberock | 5 | 4 |
| 38 | Omenwhick | Omenwick | 5 | 4 |
| 39 | Armens Grasp | Armen's Grasp | 5 | 4 |
| 36 | Vulkrum | Volkrum | 5 | 4 |
| 40 | Volkridge | Volcridge | 5 | 4 |
| 28 | HazelHallow | Hazel Hollow | 4 | 5 |

## Missing atlas links

- Thond (1) to Chala (8)
- Elmyre (2) to Chala (8)
- Elmyre (2) to Erif (12)
- Skarlstorm (3) to HowlingViel (43)
- Direford (4) to HowlingViel (43)
- Frayton (14) to Killbrooke (32)
- Past Fields (15) to Forgotten Coast (21)
- Sunder Isle (17) to Forgotten Coast (21)
- Caldemire (27) to Styr (30)
- HazelHallow (28) to Styr (30)
- Styr (30) to Killbrooke (32)
- Styr (30) to Vigilmoore (35)
- Omenwhick (38) to Volkridge (40)

## Extra legacy links

- Thond (1) to Direford (4)
- Elmyre (2) to Skarlstorm (3)
- Elmyre (2) to Direford (4)
- Direford (4) to Argoth (7)
- Lakehold (6) to Broken Plains (33)
- Argoth (7) to Everlands (34)
- Chala (8) to Achre (11)
- Rylan (9) to Achre (11)
- Erif (12) to Kesis (42)
- Frayton (14) to Spring Isle (16)
- Past Fields (15) to Spring Isle (16)
- Past Fields (15) to Sugiria (18)
- Spring Isle (16) to Sunder Isle (17)
- Spring Isle (16) to Sugiria (18)
- Sunder Isle (17) to Styr (30)
- Sugiria (18) to Blindshade (19)
- Forgotten Coast (21) to Oria (22)
- Forgotten Coast (21) to Brell (23)
- Essivar (26) to Vigilmoore (35)
- Caldemire (27) to Dawnmere (31)
- HazelHallow (28) to Dawnmere (31)
- Styr (30) to Dawnmere (31)
- Dawnmere (31) to Killbrooke (32)
- Dawnmere (31) to Vigilmoore (35)
- Dawnmere (31) to Vulkrum (36)
- Vulkrum (36) to Omenwhick (38)
- Timber Rock (37) to Armens Grasp (39)
- Omenwhick (38) to Bakas (41)
- Volkridge (40) to Bakas (41)

## Asymmetric legacy adjacency

- Skarlstorm (3) to Thond (1)
- Skarlstorm (3) to Direford (4)
- Direford (4) to Thond (1)
- Argoth (7) to Lakehold (6)
- Rylan (9) to Chala (8)
- Brell (23) to Forgotten Coast (21)
- HazelHallow (28) to Velaria (25)
- Vulkrum (36) to Bakas (41)
- Armens Grasp (39) to Timber Rock (37)
- Armens Grasp (39) to Bakas (41)
- Bakas (41) to Omenwhick (38)
- Bakas (41) to Volkridge (40)

## Invalid legacy adjacency

- Blindshade (19) to invalid ID (0)
- Whimswallow (20) to invalid ID (0)

Canonical duel generation excludes the known legacy Spring Isle row, maps aliases and uses the atlas names, realms, capital flags and links. Ocean passage is withheld from immediate travel. Completed atlas saves exclude Spring Isle during generation and restore saved adjacency. Legacy generation retains all rows. The binary DataTable remains unchanged.

Cross-check against U00 extracted reference datasets: all 42 cards and all 84 typed routes match after normalizing the apostrophe in Armen's Grasp and the route type labels.
