# Preliminary architecture feasibility

These are design investigations based on current native architecture and the requested comparison topics. Exact rule deltas await the governing files.

## Campaign and connectivity

Existing authoritative roster, turn and replication services are reusable. Campaign allocation and economy are coupled to integer territory armies and phase dispatch. A typed route record could retain stable territory IDs while adding transport eligibility and route-specific state. Compare canonical two-seat Total War to the existing lobby and store mode/version explicitly. Do not silently apply canonical constraints to a legacy mode.

## Movement and measurement

The current grid validator encodes eight-direction traversal, weighted terrain, vertical and footprint checks. Option A adapts the grid, offering predictable placement and easier AI but potentially rounding distances and directions. Option B uses continuous base geometry and spatial indexing for collision and queries, with a larger validation effort. Option C uses continuous navigation and collision throughout, with the largest pathfinding, synchronization and content migration effort. Before choosing, obtain exact measurement, base, height and terrain rules. Define a single conversion constant (centimeters per tabletop inch) after model/base calibration, then test that measured routes and edge distances match tabletop units. Do not derive physical scale from existing tile size alone.

## Lifecycle and combat

Preserve round gating, battle tokens, authoritative activation and result idempotency. Inspect exact priority ties, action/reaction windows and sequence of resolution. A typed resolution context can carry attack declarations, weapon selection, targets, intermediate dice, effects and reaction decisions through the existing server lifecycle. Physical dice results remain authoritative. Introduce additional purposes and dice types only after canonical requirements are known. Seeded numeric fixtures can exercise resolution checkpoints separately.

## Factions and persistent fighters

Current data and ability components are reusable foundations. Versioned definitions should separate printed stats, weapon profiles, usage counters and effective modifiers. A persistent fighter identity registry may be needed alongside aggregate points. Proposed accounting invariants for review: every committed fighter has one owner and one location; total reserved whole Costs are reconciled once; surviving identities transfer exactly once; casualties remove whole reserved commitments according to the approved rules. Establish reconciliation semantics before adding artifacts or unique titles.

## Sieges and campaign effects

Current payload/streaming lifecycle can host phase-specific objectives and redeployment if the governing siege rules permit. Model structures/equipment and crew ownership separately from troop points. Persistent effects, event deck, artifact identity and legendary restrictions should use common typed effect and ownership references. Exact timing, activation and victory conditions remain source-dependent.

## Risk

Highest-risk foundations are movement, persistent rosters and staged combat resolution. Existing certification blockers and binary asset inspection gaps are separate from tabletop migration. Read the canonical sections before selecting architecture or estimating detailed migration effort.

## Source-backed investigation checkpoint

- Campaign reinforcement: OT-6-1 requires a 7-point first-phase replacement and floor division later; TurnManager::ApplyReinforcementsAndResources uses ceil division. Preserve authoritative phase and budget interfaces, replace calculation with a rule-driven grant ledger that can accommodate realm bonuses and garrison deficits.
- Capital assault: OT-7-3 requires 20 deployed printed Cost and an actual ladder; SkaldConstants::CapitalAttackArmyRequirement is 10 on committed budget. Enforce on both declaration eligibility and actual roster lock; defer actual ladder placement to siege lifecycle.
- Initiative: TT-4-0 requires repeated tied roll-offs. GridBattleManager::ShouldRerollInitiativeOnTie excludes battle-map ties; other recovery branches can adjust numeric values. Preserve roll IDs and authoritative dice completion; introduce explicit roll-off purpose and repeat until unequal physical outcomes.
- Dice: Source/SkaldDice/Public/DiceRollConfig.h:140 and :144 uses TSubclassOf<ASkaldDiceD6>; SkaldDiceManager.cpp:673 spawns that type. TT-16-6 requires D4 artillery splash, OT-11-2 D10 recovery and OT-10-2 D4 artifact discovery. U01 should model die sides and roll purpose in rule data, U04 should evaluate polymorphic physical face mapping and validated numeric fixtures. Authentic physical D4/D10 requires suitable meshes and collision/face configurations.
- Combat: TT-5-2 hit thresholds match native base comparison exactly. TT-6 and TT-7 require ordered cover and Friendly Fire before weapon dice; TT-10 and TT-14 require effect windows and per-die/per-hit/total damage stages. Reuse native queue, preview and authoritative result submission, extend with typed resolution contexts. Do not select deterministic cover measurement without approval.
