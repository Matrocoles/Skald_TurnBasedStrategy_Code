"""Import staged FBXs as standalone static meshes in the Unreal Python commandlet."""
import json
from pathlib import Path

import unreal


DESTINATION = "/Game/Skald/Fighters/Tabletop"


def import_models(root):
    results = []
    editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if editor is None:
        # NullRHI Python commandlets may not initialize the editor subsystem.
        editor = unreal.new_object(unreal.StaticMeshEditorSubsystem)
    for metadata in sorted((root / "FBX").glob("SM_*.json")):
        entry = json.loads(metadata.read_text(encoding="utf-8"))
        name = metadata.stem
        path = f"{DESTINATION}/{name}"
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            results.append({"id": entry["id"], "status": "existing asset preserved", "asset": path})
            continue
        options = unreal.FbxImportUI()
        options.set_editor_property("automated_import_should_detect_type", False)
        options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
        options.set_editor_property("import_materials", False)
        options.set_editor_property("import_textures", False)
        data = options.get_editor_property("static_mesh_import_data")
        data.set_editor_property("auto_generate_collision", True)
        data.set_editor_property("combine_meshes", True)
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(metadata.with_suffix(".fbx").resolve()))
        task.set_editor_property("destination_path", DESTINATION)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", False)
        task.set_editor_property("save", False)
        task.set_editor_property("options", options)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        mesh = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(mesh, unreal.StaticMesh):
            raise RuntimeError(f"{path} did not import as a static mesh")
        bounds = mesh.get_bounding_box()
        actual = [bounds.max.x - bounds.min.x, bounds.max.y - bounds.min.y,
                  bounds.max.z - bounds.min.z]
        expected = [100 * size for size in entry["dimensions_m"]]
        if any(abs(a - b) > max(1, b * .02) for a, b in zip(sorted(actual[:2]) + actual[2:],
                                                             sorted(expected[:2]) + expected[2:])):
            raise RuntimeError(f"{path} unexpected imported scale: {actual} vs {expected}")
        if abs(bounds.min.z) > 1:
            raise RuntimeError(f"{path} ground pivot is offset by {bounds.min.z} cm")
        collision = editor.get_simple_collision_count(mesh)
        if collision < 1:
            editor.add_simple_collisions(mesh, unreal.ScriptingCollisionShapeType.BOX)
            collision = editor.get_simple_collision_count(mesh)
        if collision < 1 or not unreal.EditorAssetLibrary.save_loaded_asset(mesh):
            raise RuntimeError(f"{path} collision or save failed")
        results.append({"id": entry["id"], "status": "imported", "asset": path,
                        "dimensions_cm": actual, "minimum_z_cm": bounds.min.z,
                        "simple_collision_shapes": collision,
                        "vertices_lod0": editor.get_number_verts(mesh, 0)})
        (root / "ue-import.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
        unreal.log(f"[TabletopMesh] {entry['id']} {actual} cm, {collision} simple collision shapes")


if __name__ == "__main__":
    import_models(Path(unreal.Paths.project_saved_dir()) / "Diagnostics" / "U0281-Fighters")
