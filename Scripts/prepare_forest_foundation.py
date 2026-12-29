"""UE 5.5.4 editor-only authoring recipe. Never save the source level."""
import hashlib
from pathlib import Path

import unreal

SOURCE = "/Game/Blueprints/Maps/ForestMaps/Skald_BM_Forest_Camp_01"
TARGET = SOURCE + "_Foundation"
MASTER = "cce7eadb162fc680f4373e9f47e4b8c74793eea7947b3f4f3e30679e3ccc18f4"
# Keep the cliff group as three sight breaks, exposing the landscape apron.
ROCKS = {
    "Forest_Cliff_06_C_254": (2480, -1740, -2350, 0.48),
    "Forest_Cliff_03_C_276": (1050, -440, -2410, 0.53),
    "Forest_Cliff_01_C_317": (-1100, 820, -2220, 0.62),
}


def main():
    content = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()))
    original = content / (SOURCE.removeprefix("/Game/") + ".umap")
    output = content / (TARGET.removeprefix("/Game/") + ".umap")
    if hashlib.sha256(original.read_bytes()).hexdigest() != MASTER:
        raise RuntimeError("Check the Forest Camp source revision before applying this recipe")
    if output.exists() or unreal.EditorAssetLibrary.does_asset_exist(TARGET):
        raise FileExistsError(output)
    io = unreal.EditorLoadingAndSavingUtils
    world = io.load_map(SOURCE)
    if not world or world.get_path_name().split('.')[0] != SOURCE:
        raise RuntimeError("Unexpected source world")
    actors = {a.get_name(): a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)}
    if not ROCKS.keys() <= actors.keys():
        raise RuntimeError("Missing cliff actor")
    for name, (x, y, z, factor) in ROCKS.items():
        actor = actors[name]
        scale = actor.get_actor_scale3d()
        # Editor transform handles static components. No collision or material overrides.
        transform = actor.get_actor_transform()
        transform.translation = unreal.Vector(x, y, z)
        transform.scale3d = unreal.Vector(scale.x*factor, scale.y*factor, scale.z*factor)
        actor.set_actor_transform(transform, False, True)
        tags = list(actor.get_editor_property("tags"))
        actor.set_editor_property("tags", tags + ["SkaldScenery", "SkaldCutaway"])
        if (actor.get_actor_location()-transform.translation).length() > 0.1:
            raise RuntimeError("Transform rejected for " + name)
        unreal.log("FoundationRock %s %s" % (name, actor.get_actor_bounds(False)))
    # Open the one-base gap between the west tent and fire.
    fire = actors["GridObstacle_CampFiew01_C_3"]
    fire.set_actor_location(unreal.Vector(120, -1335, -2240), False, True)
    if (fire.get_actor_location() - unreal.Vector(120, -1335, -2240)).length() > 0.1:
        raise RuntimeError("Campfire transform rejected")
    if not io.save_map(world, TARGET) or not output.exists():
        raise RuntimeError("Could not create local battlefield")
    if hashlib.sha256(original.read_bytes()).hexdigest() != MASTER:
        raise RuntimeError("Source changed during authoring")
    unreal.log("Forest Camp duplicate saved " + str(output))


if __name__ == "__main__":
    main()
