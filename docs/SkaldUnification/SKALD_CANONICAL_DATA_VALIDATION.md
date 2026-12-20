# Canonical data validation

Baseline v2.4, 18 December 2026, amendments through #105, Map Revision 02. Developer confirmed PDF visual correctness. Independent automated PDF inspection remains unavailable.

| Dataset | Extracted records |
|---|---:|
| abilities | 68 |
| artifacts | 10 |
| campaign_actions | 7 |
| capitals | 6 |
| connections | 84 |
| factions | 4 |
| fate_cards | 30 |
| fighters | 44 |
| legendary_titles | 8 |
| realms | 6 |
| siege_equipment | 7 |
| siege_structures | 9 |
| tactical_actions | 8 |
| territories | 42 |
| universal_feats | 7 |
| weapon_profiles | 44 |

Structural validations executed successfully: 42 unique territory names; six realms and six capitals; 84 unique undirected routes with reciprocal identical type and valid endpoints (71 land, 2 major bridge, 10 ordinary sea, 1 great ocean); four factions and 44 unique fighter IDs, 11 per faction; 30 unique Fate IDs; ten artifact rows; seven feat rows; eight Legendary deed/title rows. Fighter source tables preserved including separate weapon tables. Printed strings retain units and normal/critical wound notation.

Remaining validation includes base geometry, ability inheritance, action completeness, equipment and artifact interaction cross-references, amendment exceptions, digital DataTable exports. Dataset count represents extracted records, not individually certified rules. Ability headings include shared actions and unique abilities; shared inherent rules still need explicit cross-reference. Tactical action catalog is the initial action table, not the full set of siege, reaction and terrain actions.

All 44 individual fighter cards were numerically cross-checked against their faction roster-at-a-glance table in printed roster order. Cost, maximum HP, Armour and movement in inches matched in all 176 comparisons. Multi-column weapon cards were checked for consistent repeated core statistics. Weapon-specific printed rows remain preserved; summary names/ownership/lore comparisons remain pending.

All 52 printed weapon profiles normalized into Power, D6 attack count, printed range, minimum where separately printed, maximum distance, normal wound and critical wound. Original rows retained with exact source lines. Positive values and wound order checked. Range interpretation and ability modifiers remain subject to rule review.
