"""Build tabletop static mesh derivatives and studio previews in Blender."""
import argparse
import json
import math
from pathlib import Path
import sys

import bmesh
import bpy
from mathutils import Vector
import numpy as np


def inspect_and_recalculate(mesh):
    bm = bmesh.new()
    bm.from_mesh(mesh)
    unseen = set(bm.verts)
    parts = []
    while unseen:
        pending = [unseen.pop()]
        size = 0
        while pending:
            vertex = pending.pop()
            size += 1
            for edge in vertex.link_edges:
                other = edge.other_vert(vertex)
                if other in unseen:
                    unseen.remove(other)
                    pending.append(other)
        parts.append(size)
    result = {"components": len(parts), "largest_component_vertices": max(parts, default=0),
              "nonmanifold_edges": sum(not e.is_manifold for e in bm.edges)}
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    return result


def convert(row, root, scale, budget, yaw):
    name = "SM_" + row["id"].replace("-", "_")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    with np.load(root / (row["id"] + ".npz")) as data:
        points = data["vertices"]
        faces = data["faces"]
    low, high = points.min(0), points.max(0)
    points -= ((low[0] + high[0]) / 2, (low[1] + high[1]) / 2, low[2])
    points *= scale
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(points.tolist(), [], faces.tolist())
    mesh.validate()
    mesh.update()
    model = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(model)
    bpy.context.view_layer.objects.active = model
    model.select_set(True)
    model.rotation_euler.z = math.radians(yaw)
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)
    modifier = model.modifiers.new("Gameplay triangle budget", "DECIMATE")
    modifier.ratio = min(1.0, budget / len(mesh.polygons))
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    mesh = model.data
    geometry = inspect_and_recalculate(mesh)
    bpy.ops.object.shade_smooth()
    paint = bpy.data.materials.new("Miniature")
    paint.diffuse_color = (.62, .65, .68, 1)
    mesh.materials.append(paint)

    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    fbx = root / "FBX" / (name + ".fbx")
    bpy.ops.export_scene.fbx(filepath=str(fbx.resolve()), use_selection=True,
                             object_types={"MESH"}, axis_forward="-Y", axis_up="Z",
                             apply_unit_scale=True, bake_anim=False)
    result = {"id": row["id"], "fbx": fbx.name, "triangles": len(mesh.polygons),
              "dimensions_m": list(model.dimensions), "yaw_degrees": yaw, **geometry}
    (root / "FBX" / (name + ".json")).write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(json.dumps(result), flush=True)
    scene.render.engine = "BLENDER_WORKBENCH"
    shading = scene.display.shading
    shading.light = "STUDIO"
    shading.color_type = "MATERIAL"
    shading.show_shadows = True
    shading.show_cavity = True
    scene.render.resolution_x = scene.render.resolution_y = 384
    scene.render.resolution_percentage = 100
    scene.display.render_aa = "8"
    camera = bpy.data.objects.new("Preview Camera", bpy.data.cameras.new("Preview Camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 1.38 * max(model.dimensions)
    center = Vector((0, 0, model.dimensions.z * .5))
    for direction, offset in (("front", (1, -2, .8)), ("back", (-1, 2, .8))):
        camera.location = center + Vector(offset) * max(model.dimensions)
        camera.rotation_euler = (center - camera.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str((root / "Previews" / f"{row['id']}-{direction}.png").resolve())
        bpy.ops.render.render(write_still=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--meters-per-source-unit", type=float, default=.04)
    parser.add_argument("--triangles", type=int, default=45000)
    parser.add_argument("--id", action="append")
    parser.add_argument("--yaws", type=Path, help="Optional reviewed ID to degrees mapping")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    rows = json.loads((args.root / "inventory.json").read_text(encoding="utf-8"))
    yaws = json.loads(args.yaws.read_text(encoding="utf-8")) if args.yaws else {}
    for folder in ("FBX", "Previews"):
        (args.root / folder).mkdir(exist_ok=True)
    for row in rows:
        if row["id"] and (not args.id or row["id"] in args.id):
            convert(row, args.root, args.meters_per_source_unit, args.triangles,
                    yaws.get(row["id"], 0))


if __name__ == "__main__":
    main()
