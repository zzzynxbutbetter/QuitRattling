"""What is in each interior cell, for choosing by eye the cells whose floors are smooth."""
import math
import re
import struct
import zlib
from collections import Counter
from pathlib import Path

from gamedata import masters, subrecords, zstring

# The same names as SmoothFloors::Material in src/SmoothFloors.cpp.
SMOOTH = {"Metal", "MetalSolid", "Glass", "Plastic", "CeramicMedium", "MaterialGroundTileVinyl",
          "MaterialGroundTileVinylSanctuaryHills"}
HIDDEN = re.compile(r"(^|\\)(markers?|effects|sky|fx)\\|marker|\\fx[a-z]|fog|godray|lightbeam|collision")
# What a floor is called; the Institute's and the vaults' rooms and halls have theirs built in.
FLOOR = re.compile(r"(floor|flr(?!amp))[^\\]*$|\\floors\\|interiors\\(institute|vault)\\.*(room|hall)")
NOT_FLOOR = re.compile(r"rug|carpet|floorlamp|flrlamp|ceil(?!.*floor)|wall")
GRIMY = re.compile(r"damage|rust|dirt|wet|ruin|debris|broken|gross")
# Cells worth a look: at least this many smooth-looking floor pieces, making up at least this much.
ENOUGH, SHARE = 6, 0.6
WANTED = {b"CELL", b"REFR", b"STAT", b"SCOL", b"MSWP", b"MATT", b"LIGH", b"LGTM"}
DELETED, DISABLED, COMPRESSED = 0x20, 0x800, 0x40000


def walk(path):
    """(type, form_id, flags, body) for the wanted records, in file order."""
    data = Path(path).read_bytes()
    pos = 0
    while pos < len(data):
        kind = data[pos:pos + 4]
        size, flags, form_id = struct.unpack_from("<III", data, pos + 4)
        if kind == b"GRUP":
            pos += 24
            continue
        if kind in WANTED:
            body = data[pos + 24:pos + 24 + size]
            yield kind, form_id, flags, zlib.decompress(body[4:]) if flags & COMPRESSED else body
        pos += 24 + size


def string_table(archives, plugin):
    name = f"strings\\{plugin.lower()}_en.strings"
    if name not in archives:
        return {}
    data = archives.read(name)
    count = struct.unpack_from("<I", data)[0]
    start = 8 + 8 * count
    out = {}
    for i in range(count):
        string_id, offset = struct.unpack_from("<II", data, 8 + 8 * i)
        out[string_id] = data[start + offset:data.index(b"\0", start + offset)].decode("utf-8", "replace")
    return out


class Cells:
    def __init__(self, data_dir, plugins, archives):
        self.archives = archives
        self.cells, self.bases, self.swaps, materials = {}, {}, {}, set()
        self.lights, self.templates = {}, {}  # lighting templates: their six ambient colours
        for plugin in plugins:
            path = data_dir / f"{plugin}.esm"
            if not path.exists():
                continue
            print(f"reading cells in {path.name} ...", flush=True)
            order = masters(path) + [path.name]
            strings = string_table(archives, plugin)

            def key(form_id):
                return f"{order[min(form_id >> 24, len(order) - 1)]}|{form_id & 0xFFFFFF:06X}"

            current = None
            for kind, form_id, flags, body in walk(path):
                if kind == b"REFR":
                    if current is None:
                        continue
                    if flags & (DELETED | DISABLED):
                        current["refs"].pop(key(form_id), None)
                        continue
                    values = dict(subrecords(body))
                    if b"NAME" not in values or b"DATA" not in values:
                        continue
                    ref = (key(struct.unpack("<I", values[b"NAME"])[0]), struct.unpack("<6f", values[b"DATA"]),
                           struct.unpack("<f", values[b"XSCL"])[0] if b"XSCL" in values else 1.0,
                           key(struct.unpack_from("<I", values[b"XMSP"])[0]) if b"XMSP" in values else "",
                           # A placed light's own radius, and what it adds to the light's strength.
                           struct.unpack_from("<f", values[b"XRDS"])[0] if b"XRDS" in values else None,
                           struct.unpack_from("<f", values[b"XLIG"], 4)[0] if b"XLIG" in values else 0.0)
                    current["refs"][key(form_id)] = ref
                    continue
                fields = list(subrecords(body))
                values = dict(fields)
                edid = zstring(values.get(b"EDID", b""))
                if kind == b"CELL":
                    current = None
                    if not values.get(b"DATA", b"\0")[0] & 1:  # exterior
                        continue
                    current = self.cells.setdefault(key(form_id), {"edid": "", "name": "", "refs": {}})
                    current["edid"] = edid or current["edid"]
                    if len(values.get(b"XCLL", b"")) >= 92:
                        current["lighting"] = values[b"XCLL"]
                    if b"LTMP" in values:
                        current["template"] = key(struct.unpack("<I", values[b"LTMP"])[0])
                    full = values.get(b"FULL", b"")
                    if strings and len(full) == 4:
                        current["name"] = strings.get(struct.unpack("<I", full)[0], current["name"])
                    elif full:
                        current["name"] = zstring(full)
                elif kind == b"LGTM" and b"DALC" in values:
                    self.templates[key(form_id)] = values[b"DALC"][:24]
                elif kind == b"LIGH" and b"DATA" in values:
                    _time, radius, red, green, blue, _alpha, flags = struct.unpack_from("<iI4BI", values[b"DATA"])
                    if not flags & 0x4:  # not a light that darkens
                        self.lights[key(form_id)] = {
                            "radius": radius, "colour": (red, green, blue),
                            "strength": struct.unpack("<f", values[b"FNAM"])[0] if b"FNAM" in values else 1.0,
                            "specular": "nonspec" not in edid.lower()}
                elif kind == b"STAT" and b"MODL" in values:
                    self.bases[key(form_id)] = {
                        "model": zstring(values[b"MODL"]).lower().replace("/", "\\"),
                        "swap": key(struct.unpack_from("<I", values[b"MODS"])[0]) if b"MODS" in values else ""}
                elif kind == b"SCOL":
                    parts, part = [], None
                    for sub, value in fields:
                        if sub == b"ONAM":
                            part = key(struct.unpack_from("<I", value)[0])
                        elif sub == b"DATA" and part:
                            parts += [(part, struct.unpack_from("<7f", value, at)) for at in range(0, len(value), 28)]
                    self.bases[key(form_id)] = {"parts": parts}
                elif kind == b"MSWP":
                    pairs, original = {}, None
                    for sub, value in fields:
                        if sub == b"BNAM":
                            original = material_name(zstring(value))
                        elif sub == b"SNAM" and original:
                            pairs[original] = material_name(zstring(value))
                    self.swaps[key(form_id)] = pairs
                elif kind == b"MATT" and b"MNAM" in values:
                    materials.add(zstring(values[b"MNAM"]))
        # A model's collision names each material by a CRC of its lowercase name.
        self.hashes = {name: struct.pack("<I", zlib.crc32(name.lower().encode(), 0xFFFFFFFF) ^ 0xFFFFFFFF)
                       for name in sorted(materials)}
        self.ground, self.listed = {}, None

    def list(self):
        if self.listed is None:
            print("looking over every cell's floors ...", flush=True)
            self.listed = [{"id": k, "edid": c["edid"], "name": c["name"], "refs": len(c["refs"]),
                            "potential": self.potential(k)}
                           for k, c in self.cells.items() if len(c["refs"]) > 20]
        return self.listed

    def potential(self, cell_id):
        """A guess from the floor pieces' collision materials and textures, for the user to judge."""
        total, smooth, materials = 0, 0, Counter()
        for kind in self.contents(cell_id)["kinds"]:
            model = kind["model"]
            if not FLOOR.search(model) or NOT_FLOOR.search(model.rsplit("\\", 1)[-1]) or not kind["materials"]:
                continue
            total += kind["count"]
            replaced = self.swaps.get(kind["swap"], {}).values()
            grimy = GRIMY.search(model) or sum(bool(GRIMY.search(m)) for m in replaced) * 2 > len(replaced)
            # Plain metal is a rusty sheet as often as a polished panel: only these kits' count.
            found = {m for m in kind["materials"] if m in SMOOTH and (
                m != "Metal" or re.search(r"institute|hightech\\floors|interiors\\vault", model))}
            if found and not grimy:
                smooth += kind["count"]
                materials.update({m: kind["count"] for m in found})
        if smooth < ENOUGH or smooth < SHARE * total:
            return None
        return {"share": round(100 * smooth / total), "materials": [m for m, _ in materials.most_common(3)]}

    def materials_of(self, model):
        if model not in self.ground:
            name = model if model.startswith("meshes\\") else "meshes\\" + model
            data = self.archives.read(name) if name in self.archives else b""
            self.ground[model] = [m for m, code in self.hashes.items() if code in data]
        return self.ground[model]

    def ambient(self, cell):
        """The mean of the six directional ambient colours, from the lighting template where the
        cell inherits it."""
        lighting = cell.get("lighting")
        colours = lighting[40:64] if lighting else None
        if not lighting or struct.unpack_from("<I", lighting, 88)[0] & 1:
            colours = self.templates.get(cell.get("template"), colours)
        if not colours:
            return [0.1, 0.1, 0.1]
        return [sum(colours[side * 4 + channel] for side in range(6)) / (6 * 255) for channel in range(3)]

    def contents(self, cell_id):
        """Every static piece: which mesh and texture swap, and where it stands."""
        kinds, pieces, count = [], [], Counter()
        index = {}

        def add(base_key, matrix, swap):
            base = self.bases.get(base_key)
            if not base or "model" not in base or HIDDEN.search(base["model"]):
                return
            kind = (base["model"], swap or base["swap"])
            if kind not in index:
                index[kind] = len(kinds)
                kinds.append(kind)
            count[index[kind]] += 1
            pieces.append([index[kind]] + [round(v, 3) for v in matrix])

        lights = []
        for base_key, place, scale, swap, radius, fade in self.cells[cell_id]["refs"].values():
            light = self.lights.get(base_key)
            if light:
                strength = max(light["strength"] + fade, 0.0) / 255
                lights.append([round(v, 1) for v in place[:3]] + [round(radius or light["radius"], 1)]
                              + [round(c * strength, 3) for c in light["colour"]] + [int(light["specular"])])
                continue
            matrix = transform(place[:3], place[3:], scale)
            base = self.bases.get(base_key)
            if base and "parts" in base:
                for part, at in base["parts"]:
                    add(part, combine(matrix, transform(at[:3], at[3:6], at[6])), swap)
            else:
                add(base_key, matrix, swap)
        out = []
        for i, (model, swap) in enumerate(kinds):
            materials = self.materials_of(model)
            out.append({"model": model, "swap": swap, "count": count[i], "materials": materials,
                        "smooth": bool(SMOOTH.intersection(materials))})
        ambient = self.ambient(self.cells[cell_id])
        return {"kinds": out, "pieces": pieces, "lights": lights, "ambient": ambient}


def material_name(path):
    name = path.lower().replace("/", "\\")
    at = name.find("materials\\")
    return name[at + len("materials\\"):] if at >= 0 else name


def transform(position, rotation, scale):
    """A 3x4 row-major matrix from a reference's placement. The game's angles turn clockwise."""
    (sx, cx), (sy, cy), (sz, cz) = ((math.sin(-a), math.cos(-a)) for a in rotation)
    rows = [[cy * cz, sx * sy * cz - cx * sz, cx * sy * cz + sx * sz],
            [cy * sz, sx * sy * sz + cx * cz, cx * sy * sz - sx * cz],
            [-sy, sx * cy, cx * cy]]
    return [v for row, p in zip(rows, position) for v in [row[0] * scale, row[1] * scale, row[2] * scale, p]]


def combine(outer, inner):
    out = []
    for r in range(3):
        for c in range(4):
            v = sum(outer[4 * r + k] * inner[4 * k + c] for k in range(3))
            out.append(v + outer[4 * r + 3] if c == 3 else v)
    return out
