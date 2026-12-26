"""The textures on floors and flat pieces about the world, so that debris painted on them can be spotted."""
import io
import struct
import zlib
from collections import Counter

from gamedata import masters, parse_nif, records, subrecords, zstring

# A floor piece, in game units: low, and wide both ways (walls and posts are not).
MAX_HEIGHT = 40
MIN_SIDE = 48


def is_floor(shape):
    """A flat, wide part at its piece's origin: the floor of a piece that also has walls or a ceiling."""
    if not shape["positions"]:
        return False
    x, y, z = zip(*shape["positions"])
    return (max(z) - min(z) <= MAX_HEIGHT and abs(min(z)) <= MAX_HEIGHT
            and min(max(x) - min(x), max(y) - min(y)) >= MIN_SIDE)


def placements(path, load_order, cells):
    """Count each base form's references by cell; `cells` gets cell -> (editor ID, interior)."""
    counts = Counter()

    def key(form_id):
        return load_order[min(form_id >> 24, len(load_order) - 1)], form_id & 0xFFFFFF

    with open(path, "rb") as f:
        def walk(end, cell):
            while f.tell() < end:
                header = f.read(24)
                kind = header[:4]
                size, flags, form_id = struct.unpack_from("<III", header, 4)
                if kind == b"GRUP":
                    walk(f.tell() - 24 + size, cell)
                    continue
                if kind not in (b"CELL", b"REFR") or (kind == b"REFR" and flags & 0x820):
                    f.seek(size, 1)
                    continue
                body = f.read(size)
                if flags & 0x40000:
                    body = zlib.decompress(body[4:])
                fields = dict(subrecords(body))
                if kind == b"CELL":
                    cell = key(form_id)
                    interior = struct.unpack("<H", fields.get(b"DATA", b"\0\0")[:2].ljust(2, b"\0"))[0] & 1
                    name = zstring(fields.get(b"EDID", b""))
                    if name or cell not in cells:
                        cells[cell] = (name, bool(interior))
                elif b"NAME" in fields:
                    counts[key(struct.unpack("<I", fields[b"NAME"][:4])[0]), cell] += 1

        walk(path.stat().st_size, None)
    return counts


def see_through(archives, name):
    """The share of a texture that is cut away: decals and debris overlays are mostly holes."""
    from PIL import Image
    image = Image.open(io.BytesIO(archives.read(name))).convert("RGBA")
    image.thumbnail((128, 128))
    alpha = image.getchannel("A").histogram()
    return round(sum(alpha[:128]) / max(sum(alpha), 1), 3)


def scan(data_dir, plugins, picker, find_file, fit_box):
    """Every diffuse texture on a placed floor, most placed first."""
    statics, flat, scols, counts, cells = {}, set(), {}, Counter(), {}
    for plugin in plugins:
        path = data_dir / f"{plugin}.esm"
        if not path.exists():
            continue
        print(f"floors: reading {path.name} ...", flush=True)
        load_order = masters(path) + [path.name]

        def key(form_id):
            return load_order[min(form_id >> 24, len(load_order) - 1)], form_id & 0xFFFFFF

        for kind, form_id, body in records(path, {b"STAT", b"SCOL"}):
            fields = list(subrecords(body))
            values = dict(fields)
            if kind == b"SCOL":
                parts, current = [], None
                for sub, value in fields:
                    if sub == b"ONAM":
                        current = key(struct.unpack_from("<I", value)[0])
                    elif sub == b"DATA" and current:
                        parts.append((current, len(value) // 28))
                scols[key(form_id)] = parts
            elif b"MODL" in values and b"OBND" in values:
                x1, y1, z1, x2, y2, z2 = struct.unpack("<6h", values[b"OBND"][:12])
                model = zstring(values[b"MODL"]).lower().replace("/", "\\")
                if not model.startswith("lod\\"):
                    statics[key(form_id)] = model
                    if z2 - z1 <= MAX_HEIGHT and min(x2 - x1, y2 - y1) >= MIN_SIDE:
                        flat.add(key(form_id))
        counts.update(placements(path, load_order, cells))

    # A part of a static collection lies wherever the collection is placed.
    for (form, cell), n in list(counts.items()):
        for part, copies in scols.get(form, ()):
            counts[part, cell] += n * copies

    models = {}
    for form, model in statics.items():
        models.setdefault(model, []).append(form)
    where = {}
    for (form, cell), n in counts.items():
        if form in statics:
            where.setdefault(statics[form], Counter())[cell] += n

    print(f"floors: reading {len(where)} meshes ...", flush=True)
    textures = {}
    for model, by_cell in where.items():
        name = find_file(picker.archives, model, "meshes")
        if not name:
            continue
        try:
            shapes = parse_nif(picker.archives.read(name))
            if not any(form in flat for form in models[model]):
                shapes = [s for s in shapes if is_floor(s)]  # ignore the walls and ceiling
            used = {picker.material_texture(s["material"]) or find_file(picker.archives, s["texture"] or "-", "textures")
                    for s in shapes} - {None}
            points = [(x, y) for s in shapes for x, y, z in s["positions"]]
        except Exception as e:  # one unreadable mesh must not stop the scan
            print(f"floors: {model}: {e!r}", flush=True)
            continue
        if not used or not points:
            continue
        mesh = {"model": model, "placed": sum(by_cell.values()), "box": fit_box(points),
                "forms": [f"{plugin}|{form:06X}" for plugin, form in models[model]]}
        for texture in used:
            entry = textures.setdefault(texture, {"texture": texture, "meshes": [], "cells": Counter()})
            entry["meshes"].append(mesh)
            entry["cells"].update(by_cell)

    out = []
    for texture, entry in textures.items():
        try:
            holes = see_through(picker.archives, texture)
        except Exception as e:
            print(f"floors: {texture}: {e!r}", flush=True)
            continue
        inside = Counter()
        for cell, n in entry["cells"].items():
            name, interior = cells.get(cell, ("", False))
            if interior and name:
                inside[name] += n
        out.append({"texture": texture, "seeThrough": holes,
                    "placed": sum(m["placed"] for m in entry["meshes"]), "inside": sum(inside.values()),
                    "cells": inside.most_common(6),
                    "meshes": sorted(entry["meshes"], key=lambda m: -m["placed"])})
    return sorted(out, key=lambda t: -t["placed"])
