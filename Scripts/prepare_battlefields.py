"""UE 5.5.4 full editor -ExecutePythonScript (requires editor placement services). Rebuild local boards from hash-locked masters."""
import hashlib
import json
from pathlib import Path

import unreal as ue

ROOT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
PLANS = json.loads((ROOT / "Scripts/battlefield_layouts.json").read_text())
SCENIC = "SkaldScenery"


def vec(value):
    return [value.x, value.y, value.z]


def pose(actor):
    r = actor.get_actor_rotation()
    return [vec(actor.get_actor_location()), vec(actor.get_actor_scale3d()), [r.pitch, r.yaw, r.roll]]


def check(actor, expected):
    actual = pose(actor)
    if any(abs(x-y) > .01 for row, ref in zip(actual, expected) for x, y in zip(row, ref)):
        raise RuntimeError(f"{actor.get_name()} expected {expected}, got {actual}")


def file_for(package):
    return ROOT / ("Content" + package[5:] + ".umap")


def verify(package):
    if hashlib.sha256(file_for(package).read_bytes()).hexdigest() != PLANS[package]["sha256"]:
        raise RuntimeError("Unexpected source revision " + package)


def tag(obj, prop, values):
    tags = list(obj.get_editor_property(prop))
    obj.set_editor_property(prop, tags + [v for v in values if v not in map(str, tags)])


def build(source, plan):
    verify(source)
    target = source + plan["suffix"]
    if file_for(target).exists() or ue.EditorAssetLibrary.does_asset_exist(target):
        raise FileExistsError(target)
    io = ue.EditorLoadingAndSavingUtils
    world = io.load_map(source)
    if not world or world.get_path_name().split('.')[0] != source:
        raise RuntimeError("Source world did not load " + source)
    actors = {a.get_name(): a for a in ue.GameplayStatics.get_all_actors_of_class(world, ue.Actor)}
    for key, edit in plan["actors"].items():
        actor = actors[key]
        check(actor, edit["before"])
        if edit["before"] != edit["after"]:
            transform = actor.get_actor_transform()
            transform.translation = ue.Vector(*edit["after"][0])
            transform.scale3d = ue.Vector(*edit["after"][1])
            actor.set_actor_transform(transform, False, True)
            check(actor, edit["after"])
        if edit["tags"]:
            tag(actor, "tags", edit["tags"])
        ue.log(f"BattlefieldEdit {key} {edit}")
    # Exclude the three tree crowns only. The foliage actor also contains walkable rubble.
    if source.endswith("/Ruins_01"):
        names = {"SM_Fol_TreeA_1", "SM_Fol_TreeB_1", "SM_Fol_TreeB_2"}
        found = set()
        for component in actors["InstancedFoliageActor_0"].get_components_by_class(ue.StaticMeshComponent):
            if component.static_mesh and component.static_mesh.get_name() in names:
                found.add(component.static_mesh.get_name())
                tag(component, "component_tags", [SCENIC])
        if found != names:
            raise RuntimeError("Tree mesh set changed")
    if source.endswith("/Skald_BM_Island_01"):
        # These landscape-scale formations can span 123 cells when spawned
        # on one random tile. Preserve the authored cliffs and small props.
        grid = actors["Skald_GridOverlayActor_C_1"]
        cliffs = grid.get_editor_property("environment_cliffs")
        if (cliffs.get_editor_property("min_obstacle_count"),
                cliffs.get_editor_property("max_obstacle_count")) != (0, 3):
            raise RuntimeError("Island cliff generator changed")
        cliffs.set_editor_property("max_obstacle_count", 0)
        grid.set_editor_property("environment_cliffs", cliffs)
        ue.log("BattlefieldEdit Island procedural cliff count 0-3 -> 0")
    if source.endswith("/Demonstration"):
        # Seat inset supports below existing wooden planks over gaps to the lower floor.
        system = ue.get_editor_subsystem(ue.EditorActorSubsystem)
        for i, (position, scale) in enumerate([
                ((724, 1960, -58), (3.99, .53, 1)),
                ((-735, 1900, -62), (.47, 3.01, 1)),
                ((525, -160, -58), (.49, .74, 1))]):
            template = actors["StaticMeshActor_430"]
            mesh = template.get_component_by_class(ue.StaticMeshComponent).static_mesh
            actor = system.spawn_actor_from_object(mesh, ue.Vector(*position), ue.Rotator())
            if not actor:
                raise RuntimeError("Could not place inset support")
            t = actor.get_actor_transform()
            t.translation, t.scale3d = ue.Vector(*position), ue.Vector(*scale)
            actor.set_actor_transform(t, False, True)
            actor.set_actor_label("Skald inset support " + str(i+1))
            check(actor, [position, scale, [0, 0, 0]])
            ue.log(f"BattlefieldSupport {pose(template)} -> {pose(actor)}")
    if not io.save_map(world, target) or not file_for(target).is_file():
        raise RuntimeError("Save-as failed " + target)
    verify(source)
    ue.log("BattlefieldCreated " + target)


if "-run=" in ue.SystemLibrary.get_command_line().lower():
    raise RuntimeError("Use -ExecutePythonScript in the full editor. Arena placement requires editor services.")

for package, layout in PLANS.items():
    verify(package)
    derived = package + layout["suffix"]
    if file_for(derived).exists() or ue.EditorAssetLibrary.does_asset_exist(derived):
        ue.log_warning("Retained existing local package " + derived)
        continue
    build(package, layout)
