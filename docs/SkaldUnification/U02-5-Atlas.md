# U02.5 companion • Printed campaign atlas

This independent change is based on the maritime candidate 2f975f57e3ceb3ee472fbca87cc6bf7aef0f88de. Cherry-pick the map commit onto the latest local integration branch after the maritime run. Keep all validated changes and local assets. No level, texture, data table or other binary is included.

## Placement

The source is the full 8192 × 6144 T_Skald_Overworld_8K, including its frame. PrintedAtlas.h records 42 hand-checked interior locations keyed by the names resolved during Total War setup. It uses 1250 × 937.5 reference units. Maintain each entry alongside its matching card. Positions are independent of data table order and actor IDs. The server aligns the markers after the canonical deal and again after save restoration or battle return. Legacy maps retain the old placement. The movement graph is unchanged.

The map resolver tries the WorldMap Atlas Surface actor override, a unique actor tagged SkaldAtlas, then a unique static mesh actor whose first material uses T_Skald_Overworld_8K. For a material with unusual texture indirection tag the Plane actor under Actor > Tags and save OverviewMap. Use a flat XY plane with a full UV0 image. The component transform handles rotation, translation and nonuniform scale. A 4:3 plane preserves the map aspect ratio. The code leaves the existing table dimensions alone.

Check [PrintedAtlas] in the log. UV0 means the mesh supplied the projection. XY bounds means CPU-readable vertices were unavailable or unsuitable. For packaged builds check the bounds orientation against PIE. Enable Allow CPU Access on a project-owned mesh if necessary. Do not edit engine content. Use Atlas Quarter Turns (0 to 3), Mirror Atlas U and Atlas Clearance on WorldMap to correct a transformed material or pivot. Custom cropping or tiling needs a corresponding UV correction. Multiple candidate surfaces require a unique tag or explicit override.

## Local validation

1. Compile SkaldEditor Win64 Development in 5.5.4, check UHT and relevant Blueprints. Run the full project suite. Nine portable C++ suites and 17 Python tests passed in the source workspace. Unreal was unavailable.
2. Start a fresh Total War duel. Check both peers have exactly 42 unique IDs, no Spring Isle, and 42 printed anchors. Verify Howling Veil at the top, Frayton on the left ocean arrow, Killbrooke on the right, Sunder Isle lower left and Brell below the bridge. Confirm all six capital stars are visible.
3. Press North Up from several camera angles. Check that focus and zoom hold. Click troop counts, including opponents off turn and legal retreats. Inspect land, bridge, sea and ocean lists on the selection card. Test both widescreen and ultrawide. Verify the Voyages modal remains open and blocks the labels underneath.
4. Check an existing tabletop save and a battle return. Compare actor positions with SpawnedLocations and inspect host/client screenshots. Confirm all canonical links remain intact and the great ocean never becomes immediate adjacency. Test the legacy path with alignment disabled.

## Local integration evidence

See [U02.5.1 validation](U02-5-1-Validation.md) for the integrated maritime conflict resolution, actual Plane material/UV inspection, runtime graph and anchor checks, build and rendered multiplayer results.
