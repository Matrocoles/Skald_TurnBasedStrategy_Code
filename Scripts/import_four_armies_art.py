"""Install reviewed portraits and independent LOD copies from the Blender worker."""
import json
import os
from pathlib import Path

import unreal


def task(source, folder, name, options=None):
    path = f"{folder}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return None
    job = unreal.AssetImportTask()
    for key, value in dict(filename=str(source.resolve()), destination_path=folder,
                           destination_name=name, automated=True, save=False,
                           replace_existing=False).items():
        job.set_editor_property(key, value)
    if options is not None:
        job.set_editor_property("options", options)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([job])
    asset = unreal.EditorAssetLibrary.load_asset(path)
    if not asset:
        raise RuntimeError(f"Import failed: {path}")
    return asset


def install(root):
    editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if editor is None:
        editor = unreal.new_object(unreal.StaticMeshEditorSubsystem)
    approved = json.loads((root / "approved.json").read_text(encoding="utf-8"))
    results = []
    for key in approved:
        suffix = key.replace("-", "_")
        model_dir = root / key
        name = "SM_" + suffix
        portrait = task(model_dir / f"T_{suffix}.png", "/Game/Skald/Fighters/Portraits", "T_" + suffix)
        if portrait and not unreal.EditorAssetLibrary.save_loaded_asset(portrait):
            raise RuntimeError(f"Could not save portrait: {key}")
        ui = unreal.FbxImportUI()
        ui.set_editor_property("automated_import_should_detect_type", False)
        ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
        for prop in ("import_materials", "import_textures"):
            ui.set_editor_property(prop, False)
        mesh = task(model_dir / f"{name}_LOD0.fbx", "/Game/Skald/Fighters/Tabletop/Optimized", name, ui)
        if mesh:
            for level in (1, 2):
                if editor.import_lod(mesh, level, str((model_dir / f"{name}_LOD{level}.fbx").resolve())) != level:
                    raise RuntimeError(f"LOD {level} import failed: {key}")
            bounds = mesh.get_bounding_box()
            if editor.get_lod_count(mesh) != 3 or abs(bounds.min.z) > 1 or not 30 < bounds.max.z < 550:
                raise RuntimeError(f"Unexpected LODs, scale or ground pivot: {key}")
            if editor.get_simple_collision_count(mesh) < 1:
                editor.add_simple_collisions(mesh, unreal.ScriptingCollisionShapeType.BOX)
            if editor.get_simple_collision_count(mesh) < 1:
                raise RuntimeError(f"Missing collision: {key}")
            if not unreal.EditorAssetLibrary.save_loaded_asset(mesh):
                raise RuntimeError(f"Could not save optimized mesh: {key}")
        results.append({"id": key, "portrait": "saved" if portrait else "preserved",
                        "mesh": "saved with 3 LODs" if mesh else "preserved"})
        (root / "unreal-import.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
        unreal.log(f"[FourArmiesArt] {results[-1]}")


if __name__ == "__main__":
    default = Path(unreal.Paths.project_saved_dir()) / "Diagnostics" / "U0282-Trial"
    install(Path(os.environ.get("SKALD_REVIEWED_ART", str(default))))
