# U02.8.4.1 — Champions of Skald

Development candidate based on Measured Battlefield integration 6cf40f6c76942097cf0ee475b610966e27100073. Use disposable pilot saves. The change is opt-in on both peers. The measured pilot without Champions retains its previous ability loadout.

```text
-SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions
```

For Scripts/test_network_match.py append `--four-armies --art-of-war --champions` to a supported editor scenario. The launcher checks for Champions startup markers on both peers. A distinct network identifier separates this pilot from ordinary measured clients. Verify actual rejection before certification.

## Player experience

Select a fighter and open its portrait. Both inspection sheets show the unique ability, current lock state, earned feats, printed restrictions and a scrollable list of unlock conditions. The header changes after resolution and a brief command hint announces the first unlock. The ability rules are previews. The individual effects and illustrated icons are future work. No effectiveness or balancing conclusions should be drawn from these matches. The pilot suppresses the legacy faction and army-cost ability definitions during roster creation and component loadout. Separate tabletop mechanics already implemented outside those definitions remain.

## How unlocks work

Volume I §§10–10.9 and Volume III govern this pass. The generator reads the checked-in ability and fighter datasets. Only the 44 unique entries are indexed. Run `python Scripts/generate_champions.py --check` and `python Scripts/test_champions.py`.

The server evaluates standard measured full attacks using the actual target, declared spell distance, final faces after rerolls, and HP after mitigation. The battle manager owns First Blood. Each pawn owns its own pending and earned state, even for duplicate profiles. The replicated mask excludes pending awards. Synchronous outcome delegates run before publication. Publication precedes queued activation release. Feats grant no extra actions or refreshes.

| Rule | Current reach |
|---|---|
| First Blood and Kill Shot | Live on eligible basic enemy attacks with actual HP loss |
| Critical Strike | Final natural six on eligible basic attacks |
| Precision | All final dice hit in the full basic attack |
| Survive the Blow | Enemy hit rolls reached with zero HP loss, including all misses |
| Arcane Focus | Enemy spell hit by a Mage at printed maximum, tolerance 0.000001 inch |
| Hold the Line | Portable rule only. Requires real capital objectives and valid surfaces at round boundaries |
| Fate unlocks | Portable state transitions only. Blood Moon and Ancestral Awakening choices remain pending |
| Reactions, secondary dice, Charge, split Frenzy, direct artillery and exclusions | Portable eligibility model. Runtime attacks outside the basic full-attack path still require explicit dispatch |
| Limits | Unique-use counters for action, activation, round and battle. Effect handlers must consume them. Per-hit and continuous effects require their own handlers |

Keep the same battle state across future siege phases. Do not call the new-battle reset for a phase change. A fresh engagement must start locked even for a named Legend or a surviving warband member. Mid-battle serialization, siege phase transfer, asynchronous reaction ordering and full Fate choices are open. Campaign saves must not grant permanent feats. No live Legend elevation is enabled.

## Evidence and Windows validation

GCC C++17 passed ChampionRules, MeasuredField and PrintedCombat with warnings as errors. ChampionRules also passed undefined behavior sanitization. Four Python catalog tests and generation checks passed. The source descriptions were checked against the supplied Volume III text. Windows builds, Unreal automation, replication, actual HUD layout and gameplay remain unverified here.

1. Preserve assets, saves, configuration, existing modifications and stashes. Integrate on a separate branch. Compile UE 5.5.4 UHT, SkaldEditor and Skald Win64 Development. Run default, measured and Champions automation including Skald.FourArmies.ChampionFramework. Check Blueprint statuses individually where available.
2. Compare both peer rosters and component slots against the measured baseline without Champions. Demonstrate rejection of mismatched peers. Match authoritative and client masks by battle, side and fighter instance. Use repeated profiles, transfers of initiative, fresh battles and teardown.
3. Force final natural six, failed cover, friendly redirection, prevented damage, all misses, exact printed spell range and shortened White Mist range. Compare physical and numeric paths. Verify First Blood can be earned once, both parties can unlock together, and no triggering interaction sees its own award. Add live fixtures and capture evidence.
4. Inspect friendly and enemy sheets, scrolling, notices and long descriptions at 1600×900 and 2560×1080. Exercise both faction pairings and reversed initiative with 35 ms latency, 1% loss and 5 ms jitter.
5. Repeat the U02.8.3.1 withdrawal scenario through battle completion and campaign reconciliation. Check natural revolt and conquest, cold restoration, fresh-match reset, AI travel, multiple blockers, dense deployment and packaged combat as resources permit. Record incomplete runs separately.
