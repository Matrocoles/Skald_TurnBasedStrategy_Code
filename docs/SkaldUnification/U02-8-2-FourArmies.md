# U02.8.2 — Four Armies

Integration candidate based on 670ce4bce4ba21871f3158166af3693de175688a. Use a fresh campaign with -SkaldFourArmies on every process. Without the flag the legacy roster remains available. Keep saves separate. There is no save migration or automatic mixed-mode connection guard in this candidate.

## Scope

The four existing faction enum values Human, Orc, Dwarf and Elf carry KIN, IRN, RUN and OME respectively. The standalone menu, lobby, AI pool and player setup use the four options. Existing faction colors and abilities remain transitional. UI names are separate from replicated IDs. Both roster providers use the same generated catalog. The native pawn binds its display mesh at server assignment and client replication. Its capsule remains responsible for selection. Small vertical adjustments use the existing terrain trace and are limited to a quarter capsule half-height. A missing mesh logs an error and shows a cone. Treat this as a failed asset check.

Volume III provides all names, costs, HP, armour and movement. The first weapon supplies Power, attack dice, maximum range and normal/critical wounds. The engine adds critical bonus damage, so the catalog adapter subtracts normal damage from printed critical damage. The existing grid uses the printed inch counts as provisional cell counts. Secondary attacks, minimum range, base geometry, feat unlocks, abilities, full tabletop combat and live elevation remain open. Native pawns require local inspection of materials, decals, health bars, sockets, facing, footprint and hit feedback.

## Checks completed outside Unreal

- python Scripts/generate_four_armies.py --check reproduced 44 profiles from fighters.json and the U02.8.1 inventory. Regenerate by omitting --check.
- python Scripts/test_four_armies.py passed four tests covering both printed table formats, mismatched identities, normalized cost drift and reproducibility.
- g++ -std=c++17 -Wall -Wextra -pedantic Tests/FourArmies.cpp passed. The portable test checks 44 IDs, 44 mesh paths and exact spending for budgets 1 through 120 in each faction. This checks arithmetic feasibility only.
- Blender 4.3.2 synthetic icosphere STL smoke test produced a transparent 512px PNG and FBX levels with 44100, 17640 and 5880 triangles. Actual STL cleanup, Blender 3.0 compatibility, Unreal builds and live games remain unverified.

## Local integration

1. Run UE 5.5.4 UHT and both Win64 Development builds. Run the full legacy regression suite and Skald.FourArmies.Catalog with the flag. The latter checks mesh loading only in the flagged run. Exercise all four factions and verify all 44 models on both peers.
2. Add --four-armies to the existing Scripts/test_network_match.py command with --tabletop --observe-sync --capture-dice --camera-check --miniature-preview. In this mode the driver validates native paths without swapping meshes. Run both initiative orders and inspect actual screen captures. Check AI enrollment, revolts, four-seat lobby, rejection of legacy submissions, exact commitments, save/relaunch, artifact custody, retreat, death, campaign return and fresh reset.
3. For optional visual derivatives run one Blender process per inventory ID, first testing KIN-03, IRN-09 and RUN-09. Use an unused output directory. Example from project root

        blender -b --python-exit-code 1 -P Scripts/prepare_four_armies.py -- "M:/Skald Fighters - Current.zip" Saved/Diagnostics/U0282-Trial KIN-03

   The worker verifies the source STL digest, uses the prior scale of 0.04 metres per unit, skips vertex clustering and writes three FBXs, a studio portrait and review.json. Inspect nonmanifold edges, normals, small weapons, UV islands, texture stretch, base contact, forward axis and silhouette before adopting. Smart projection alone cannot certify painting quality. Import approved portraits as /Game/Skald/Fighters/Portraits/T_KIN_03 etc. Import approved LODs into copies first, keeping original staged assets recoverable. No derivative is installed automatically.
4. Require an explicit mode compatibility check, save isolation or migration, verified profile bindings and a fresh cook before making the mode default. Record remaining gaps and timings. Preserve illustrated assets, models, saves, local changes and stashes.
