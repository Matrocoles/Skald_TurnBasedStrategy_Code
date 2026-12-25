"""Blender background worker. Process one inventory ID per invocation to bound memory."""
import csv
import hashlib
import json
import math
from pathlib import Path
import sys
import tempfile
import zipfile

import bpy
import bmesh
from mathutils import Vector


sys.path.insert(0, str(Path(__file__).resolve().parent))
from four_armies_budget import reduce_to_budget


def simplify(obj, target):
    def measure():
        mesh = obj.data
        mesh.calc_loop_triangles()
        return len(mesh.loop_triangles)

    def collapse(ratio):
        dec = obj.modifiers.new('Reduce', 'DECIMATE')
        dec.ratio = ratio
        dec.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=dec.name)

    source = obj.data.copy()
    try:
        return reduce_to_budget(target, measure, collapse), 0.0
    except ValueError:
        # Degenerate/nonmanifold STL regions can impose a hard floor on edge
        # collapse. Rebuild only the stalled derivative at a fine voxel size.
        obj.data = source
        voxel_size = obj.dimensions.length / 420
        modifier = obj.modifiers.new('Repair stalled topology', 'REMESH')
        modifier.mode = 'VOXEL'
        modifier.voxel_size = voxel_size
        bpy.ops.object.modifier_apply(modifier=modifier.name)
        return reduce_to_budget(target, measure, collapse), voxel_size
    finally:
        if not source.users:
            bpy.data.meshes.remove(source)


def build(src, out, key):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if bpy.app.version >= (4, 0, 0):
        bpy.ops.wm.stl_import(filepath=str(src))
    else:
        bpy.ops.import_mesh.stl(filepath=str(src))
    obj = bpy.context.object
    obj.name = 'SM_' + key.replace('-', '_')
    mesh = obj.data
    bounds = [Vector(v) for v in obj.bound_box]
    center = (bounds[0] + bounds[6]) / 2
    center.z = min(v.z for v in bounds)
    from mathutils import Matrix
    mesh.transform(Matrix.Scale(0.04, 4) @ Matrix.Translation(-center))
    report = {}
    for level, target in enumerate((45000, 18000, 6000)):
        history, voxel_size = simplify(obj, target)
        mesh = obj.data
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bad = sum(not e.is_manifold for e in bm.edges)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bm.to_mesh(mesh)
        bm.free()
        mesh.calc_loop_triangles()
        count = len(mesh.loop_triangles)
        if not 0 < count <= target:
            raise ValueError(f'{key} LOD{level} after normals: {count} triangles')
        floor = min(v.co.z for v in mesh.vertices)
        if abs(floor) > 0.01:
            raise ValueError(f'{key} LOD{level} excessive base drift {floor}')
        mesh.transform(Matrix.Translation((0, 0, -floor)))
        mesh.update()
        if level == 0 or voxel_size:
            bpy.ops.object.mode_set(mode='EDIT')
            bpy.ops.mesh.select_all(action='SELECT')
            bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.003)
            bpy.ops.object.mode_set(mode='OBJECT')
        uv = mesh.uv_layers.active
        if not uv or not all(math.isfinite(n) for v in uv.data for n in v.uv):
            raise ValueError('Invalid UVs')
        report[level] = dict(triangles=count, reductions=history, repair_voxel_size=voxel_size,
                             floor_shift=-floor, nonmanifold_edges=bad,
                             min_z=min(v.co.z for v in mesh.vertices))
        bpy.ops.export_scene.fbx(filepath=str(out / f'{obj.name}_LOD{level}.fbx'),
                                 use_selection=True, object_types={'MESH'}, bake_anim=False,
                                 axis_forward='-Y', axis_up='Z', apply_unit_scale=True)
        if level == 0:
            scene = bpy.context.scene
            scene.render.engine = 'BLENDER_WORKBENCH'
            scene.display.shading.light = 'STUDIO'
            scene.display.shading.color_type = 'SINGLE'
            scene.display.shading.single_color = (0.75, 0.61, 0.39)
            scene.display.shading.show_cavity = True
            scene.render.film_transparent = True
            scene.render.resolution_x = scene.render.resolution_y = 512
            scene.render.resolution_percentage = 100
            scene.render.image_settings.file_format = 'PNG'
            scene.render.image_settings.color_mode = 'RGBA'
            bpy.ops.object.camera_add()
            cam = scene.camera = bpy.context.object
            aim = sum((Vector(c) for c in obj.bound_box), Vector((0,0,0))) / 8
            cam.location = aim + Vector((3,-9,3))
            cam.rotation_euler = (aim - cam.location).to_track_quat('-Z', 'Y').to_euler()
            cam.data.type = 'ORTHO'
            cam.data.ortho_scale = obj.dimensions.length * 1.03
            scene.render.filepath = str(out / ('T_' + key.replace('-', '_') + '.png'))
            bpy.ops.render.render(write_still=True)
            bpy.ops.object.select_all(action='DESELECT')
            obj.select_set(True)
            bpy.context.view_layer.objects.active = obj
    (out / 'review.json').write_text(json.dumps(report, indent=2))


def main():
    archive, destination, key = sys.argv[sys.argv.index('--') + 1:]
    inventory = Path(__file__).resolve().parents[1] / 'docs/SkaldUnification/U02-8-1-FighterInventory.csv'
    with inventory.open(encoding='utf-8-sig', newline='') as f:
        row = next(r for r in csv.DictReader(f) if r['id'] == key)
    with zipfile.ZipFile(archive) as z:
        raw = z.read(row['source_path'])
    if hashlib.sha256(raw).hexdigest() != row['sha256']:
        raise ValueError('STL checksum mismatch')
    out = Path(destination).resolve() / key
    out.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / 'input.stl'
        src.write_bytes(raw)
        build(src, out, key)


if __name__ == '__main__':
    main()
