# U02 local integration validation

Validated on 20 December 2026 using Unreal Engine 5.5.4, local project assets and Windows. Source commit tested: da660dd745d4ae7383f89ba75c067a6831355115, a direct descendant of 5756c9482397fc627a69f8456b98cc54b78f7b9c. The local branch tracks origin/codex/skald-integrated-u02. The existing working tree assets, editor configuration, generated diagnostics and stash were preserved during the branch switch. No gameplay source correction was needed to pass the executed scenarios.

## Results

| Scenario | Actual result | Evidence |
|---|---|---|
| SkaldEditor Win64 Development | Passed on first build. 21 actions, 108.06 seconds total, 53.14 seconds UBA. MSVC 14.38.33145, Windows SDK 10.0.22621.0. | [Build excerpt](Diagnostics/U02-Build-excerpt.txt) |
| Unreal regression suite | 67 passed (44 clean, 23 with warnings), 0 failed, 0 skipped/in progress. | [Report](Diagnostics/U02-NetworkMatch-t025i43z-Report.json), [individual tests](Diagnostics/U02-NetworkMatch-t025i43z-AutomationTests.json) |
| Python trace and launcher unit tests | 6 passed, including intentional mismatched ID fixture rejection. | Run python -B -m unittest discover -s Tests |
| Portable income fixture | Passed all 64 complete-realm combinations, garrison allocation constraints, no-capital income and first-turn attack-target limits. | Tests/CampaignIncome.cpp built and run with MSVC C++17 |
| Portable opening fixture | Passed atlas, 36 die-roll pairs and 1,000 modeled openings. | Tests/TotalWarOpening.cpp built and run with MSVC C++17 |
| Default tabletop placement | Passed 4 checkpoints, 28 batches, player 256 campaign opener, 41.69 s. | [Report](Diagnostics/U02-NetworkMatch-8m2jorwa-Report.json) |
| Reversed tabletop placement with 35 ms lag, 1% loss, 5 ms jitter | Passed 4 checkpoints, 28 batches, player 257 campaign opener, 39.89 s. | [Report](Diagnostics/U02-NetworkMatch-1kajwye4-Report.json) |
| Tabletop tactical smoke | Passed all 15 checkpoints, 28 batches, player 256 campaign opener, 108.93 s. | [Report](Diagnostics/U02-NetworkMatch-xfmf1px4-Report.json) |
| Additional tabletop tactical smoke with 35 ms lag, 1% loss, 5 ms jitter | Passed all 15 checkpoints, 28 batches, player 257 campaign opener, 80.49 s. | [Report](Diagnostics/U02-NetworkMatch-_9bs7aov-Report.json) |

All four live network scenarios used a same-machine headless Development Editor listen server and separate remote client process. The opening verifier checked the actual authority trace for two independent contests, chosen first players, legal alternating batches, 21 holdings, three capitals, 120 total points and 30 garrison points per seat. The peers reported identical 42 unique territory IDs (IDs 1 through 43 excluding 16). Default and reversed decisions were confirmed by the verifier. The placement test does not independently compare every client actor or inspect rendered UI.

Both tactical smoke runs reached battle preparation, fighter selection, tactical round and two legal attack presentations. Matching raw authoritative dice GUIDs and faces, army/ownership return, local victory/defeat result views, dismissal, active player resumption and settled public state passed. Public-state sample hashes and extracted host/client trace markers are included with the reports. The smoke driver deliberately calls EndBattle after two completed attack presentations. The tactical conclusion is therefore an integration fixture and does not certify a natural battle or conquest. No new production defect was reproduced in these scenarios, and no C++ or gameplay parameter changes were made during validation.

The previous unification compilation failure (StartingResources missing from the new translation unit) was already fixed in the tested checkpoint and did not recur.

## Reproduction

Run using the existing local Windows project and UE 5.5.4, keeping the editor closed for builds. Each command writes its own Saved/Diagnostics/NetworkMatch-* archive.

    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --build --rules-only --timeout 180
    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --placement-only --timeout 240
    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --placement-only --reverse-choices --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 240
    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --observe-sync --timeout 600
    python -B Scripts/test_network_match.py --engine-root D:/UE5.5.4 --tabletop --observe-sync --pkt-lag 35 --pkt-loss 1 --pkt-jitter 5 --timeout 600
    python -B -m unittest discover -s Tests

The two portable fixtures were compiled with Visual Studio vcvars64 and cl /EHsc /std:c++17 with assertions enabled, then executed from Saved/Diagnostics. No compiler binaries are included in this commit.

## Outstanding validation and development

- Human-versus-production-AI opening, rendered input/choice widgets, separate physical machines, explicit tie-reroll coverage, out-of-turn/duplicate/short-batch input, reinforcement repair and mid-reinforcement save/load have separate verification requirements. The portable/synthetic tests are narrower than live integration.
- First-seat and second-seat first-turn grants, capital loss and later floor-based/realm income, first-turn two-distinct-target limits across battle return and next turn, and campaign seat persistence still need targeted Unreal integration fixtures.
- Current campaign version 1 changes canonical income, capital deficit priority, first-turn targeting and per-player turn state. The review identifies remaining Volume II conflicts: actual capital assault Cost and ladder prerequisites; three mixed end-of-turn actions instead of separate Engineering/Treasure/Movement phases; Fates, ordered revolts, ocean travel/attrition, neutral growth, artifact cash-ins, locked survivor rosters, healing and canonical victory reconciliation. Preserve rule authority and legacy behavior while addressing them.
- Natural five-battle sequence, ordinary conquest victory/defeat, restored-save victory and a complete game from normal initial setup remain unverified. Prior round-12 archer stall requires independent driver/AI comparison.
- Packaged build, rendered UI and separate-machine tests were not run for U02. Local asset changes include newly referenced campaign/battle maps and are still outside the source branch. A clean remote checkout does not reproduce the local content baseline.
- The existing U00 registry and parity matrix remain incomplete. Update governing rule classifications as implementation evidence accumulates; the passing network smoke is not full tabletop parity.

Read [U02 review](U02-Review.md), [handoff](HANDOFF.md), and [canonical roadmap](SKALD_UNIFICATION_ROADMAP.md) for follow-on priorities.
