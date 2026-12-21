# U02.4.1 | Tactical artifact integration candidate

Parent db8aefc063ed63ef4609eef969cff0807eaab1cf. The parent validation applies to U02.4 only. This branch needs a Windows Unreal build and live verification.

## Player flow

In the compact battle HUD, armies carrying artifacts get a planning step after roster lock and spawn, before initiative. The server suggests a carrier. Use Next item and Carrier > to cycle through the available items and fighters. Slot numbers distinguish fighters with the same profile. Each item has a silhouette and a tooltip. Gold marks major items, silver marks lesser ones. Activate replaces conflicts. Deactivate keeps custody. Hold use pauses optional abilities. Attackers can leave items at the origin. Lock in accepts the side’s choices. A 45-second fallback accepts outstanding selections. A side without items proceeds automatically. The older designer HUD has no custom controls and relies on fallback assignments.

In combat, inspect a carrier to see its item. Elect Auto use or Hold use before the relevant event. Approach a drop with the active fighter. Use Carry to leave the item inactive or Equip to replace conflicting effects. Either costs one action. The active fighter's footprint must overlap or touch the drop. Markers at one location stack. Cycle through the items to select one. The server checks participant ownership, membership, phase, action budget, contact and presentation state.

## Rule mapping and assumptions

Volume I §§8 and 14, Volume II §10. Carried and active masks are separate. Only one major and one of each category may be active. Uses are tracked per item across transfers. Round refresh preserves Amulet use. A new tactical engagement clears drops, usage, planning and home selections. The suppression flag is provided for future Fate integration. No Fate currently sets it.

- Crown grants two dice on a normal personal attack and Dominion grants one die to another eligible nearby ally without an ATK item. Gauntlets and Amulet add one die. Gauntlets reroll the first failed melee die. Amulet heals a wounded carrier at activation.
- Blade and Ring translate POW to the current Strength comparison. Blade adds one to each full attack hit. Ring adds two to the first successful full attack hit under Auto use.
- Heart, Whisper and Breastplate translate ARM to Defence. Whisper gets extra protection against non-melee personal attacks. Heart and Breastplate reduce aggregate damage with a floor of one.
- Pendant and Boots add two movement. Pendant is automatically declared when a legal normal move would otherwise be out of budget due to terrain. Boots reroll the first failed disengagement check. Ordinary Disengage now uses current movement, one D6 per adjacent enemy and spends an action on failure even in battles without artifacts. Elf currently stands in for Omenwood, excluding IDs ending in Ent.

The current grid approximation uses footprint distances and cell adjacency. Normal PerformAttack is the full attack path. Other ability attacks are conservatively excluded from full-only effects. Exact tabletop inches, standing and knockdown conditions, separate reaction and secondary attack classification, shared reroll history with future Fate effects, player choice of a particular successful die, charge, artillery, two-stage sieges and fighter identities across battles remain open. The physical tray displays original rolls. Follow-up rerolls and healing use the authority combat stream with HUD feedback. Raw odds omit conditional effects.

The terminal battle model assumes occupation, a hold or a mutual wipe. All committed items settle on the target stack, including items recovered by the victor. The attacking source retains the Leave home subset. Neutral forces keep captured items. Full pre-battle evacuation uses U02.4 custody. Partial capital withdrawal still leaves items at the garrison. Survivor-specific exits, simultaneous loss adjudication and maritime losses need separate work. AI prioritizes compatible profiles, uses automatic effects and can pick up a nearby item on activation. It does not plan a route to distant drops.

## Windows validation

Build SkaldEditor Win64 Development with UE 5.5.4 and run all Skald tests, including Skald.Battle.Artifacts.Custody and Skald.Battle.Artifacts.Wounds. Compile the affected Blueprints. Run the U02.4 scenarios unchanged. Then extend the editor launcher using these flag sets, with existing editor/project/timeout arguments.

- --tabletop --engineering --tactical-artifacts
- --tabletop --natural-revolts --tactical-artifacts

Repeat each with --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5. The first scenario seeds a relic at each seat's capital in round two, moves it with ladders and probes a forbidden relay. Compare both final custody lists with the issued orders. The second seeds a pendant in a populated neutral field and requires both peers to observe the same defender slot and final item under the conquering owner. A natural loss is valid gameplay but supplies no conquest evidence. These controlled fixtures are editor-only. They do not test live offerings.

Inspect 1600×900 and 2560×1080. Test both human sides and AI, duplicate fighter names, swapping majors, deactivation, pre-activation Hold on a wounded Amulet carrier, leave home, failed attacks, pickup on the last action, out-of-range rejection, a spent Amulet changing sides, and an immediate subsequent battle with no artifacts. Confirm HP, action counts and ownership before and after return. Confirm fresh save/relaunch and prior saves using isolated slots. Keep binary evidence local.

Portable tests cover loadout combinations, hit modifiers, reductions, reroll sequences and synthetic peer logs. No editor, rendered, packaged or remote runtime result is claimed here.


## Integration validation

See [U02.4.1 validation](U02-4-1-Validation.md) for local engine compilation, regression and multiplayer evidence, corrections and outstanding parity gaps.
