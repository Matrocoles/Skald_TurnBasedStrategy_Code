"""Inventory the supplied binary STLs and stage meshes for Blender 3.x."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import zipfile

import numpy as np


FACTIONS = {"Kingsworn": "KIN", "Ironfist Clans": "IRN",
            "Runebound Holds": "RUN", "Omenwood Covenant": "OME"}
FACET = np.dtype([("normal", "<f4", 3), ("corners", "<f4", (3, 3)), ("attribute", "<u2")])


def canonical_name(value):
    return re.split(r"\s+[—–]\s+", value, maxsplit=1)[0].strip()


def stage(archive, catalog, output):
    output.mkdir(parents=True, exist_ok=True)
    profiles = json.loads(catalog.read_text(encoding="utf-8"))["entries"]
    by_name = {(p["faction_id"], canonical_name(p["name"])): p for p in profiles}
    entries, hashes = [], {}
    with zipfile.ZipFile(archive) as source:
        for member in source.infolist():
            path = PurePosixPath(member.filename)
            if path.suffix.lower() != ".stl":
                continue
            raw = source.read(member)
            digest = hashlib.sha256(raw).hexdigest()
            count = int.from_bytes(raw[80:84], "little")
            if not count or len(raw) != 84 + count * FACET.itemsize:
                raise ValueError(f"Malformed or unsupported binary STL: {path}")
            facets = np.frombuffer(raw, dtype=FACET, offset=84)
            corners = facets["corners"]
            if not np.isfinite(corners).all():
                raise ValueError(f"Nonfinite vertex coordinates: {path}")
            points = corners.reshape(-1, 3)
            minimum, maximum = points.min(0), points.max(0)
            normal = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
            degenerate = int(np.count_nonzero(~normal.any(axis=1)))
            reversed_normals = int(np.count_nonzero(np.einsum("ij,ij->i", normal, facets["normal"]) < 0))
            profile = by_name.get((FACTIONS.get(path.parent.name), path.stem))
            row = {"source": str(path), "sha256": digest, "triangles": count,
                   "bounds_min": minimum.tolist(), "bounds_max": maximum.tolist(),
                   "dimensions": (maximum - minimum).tolist(), "degenerate_triangles": degenerate,
                   "opposed_stl_normals": reversed_normals, "duplicate_of": hashes.get(digest),
                   "faction": FACTIONS.get(path.parent.name),
                   "id": profile["id"] if profile else None,
                   "name": profile["name"] if profile else None,
                   "confidence": "exact faction and name" if profile else "unresolved"}
            hashes.setdefault(digest, str(path))
            if profile:
                # Keep the archive as the high-resolution master. Generate a separate
                # spatially clustered derivative at a resolution relative to its span.
                step = float(max(maximum - minimum)) / 256
                if step <= 0:
                    raise ValueError(f"Zero-sized STL: {path}")
                cells = np.floor((points - minimum) / step).astype(np.int32)
                key = (cells[:, 0] * 258 + cells[:, 1]) * 258 + cells[:, 2]
                _, indices = np.unique(key, return_inverse=True)
                weights = np.bincount(indices)
                vertices = np.stack([np.bincount(indices, weights=points[:, axis]) / weights
                                     for axis in range(3)], axis=1)
                faces = indices.reshape(-1, 3)
                keep = ((faces[:, 0] != faces[:, 1]) & (faces[:, 0] != faces[:, 2])
                        & (faces[:, 1] != faces[:, 2]))
                faces = faces[keep]
                _, unique_faces = np.unique(np.sort(faces, axis=1), axis=0, return_index=True)
                faces = faces[np.sort(unique_faces)]
                row["derivative_triangles"] = len(faces)
                np.savez(output / (profile["id"] + ".npz"),
                         vertices=vertices.astype(np.float32), faces=faces.astype(np.int32))
            entries.append(row)
            (output / "inventory.json").write_text(json.dumps(entries, indent=2, ensure_ascii=False), encoding="utf-8")
            print(f"{path} | {count} triangles", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--catalog", type=Path, default=Path(
        "docs/SkaldUnification/SKALD_CANONICAL_DATA/fighters.json"))
    args = parser.parse_args()
    stage(args.archive, args.catalog, args.output)
