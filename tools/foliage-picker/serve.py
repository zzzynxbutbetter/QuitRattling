"""Local web server for choosing the meshes and sounds used for bush and tree rustling.

    python tools/foliage-picker/serve.py

Game assets are read from the installed game on demand and cached under build/, never committed.
The choices are saved to data/foliage_picks.json.
"""
import argparse
import io
import json
import math
import re
import struct
import subprocess
import sys
import threading
import webbrowser
from collections import Counter
from hashlib import sha1
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

from cells import Cells, material_name
from gamedata import Archives, masters, parse_nif, records, subrecords, zstring

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
CACHE = REPO / "build" / "foliage-picker"
PICKS = REPO / "data" / "foliage_picks.json"
CELLS = REPO / "data" / "smooth_cells.json"
PLUGINS = ["Fallout4", "DLCRobot", "DLCworkshop01", "DLCCoast", "DLCworkshop02",
           "DLCworkshop03", "DLCNukaWorld"]
VEGETATION = re.compile(r"(^|\\)landscape\\(plants|trees|grass|forest|vines)\\"
                        r"|shrub|(?<!am)bush|bramble|hedgerow|sapling|cattail")
# Debris underfoot, to list beside the plants. The names match the mesh flags.
UNDERFOOT = {
    "pebbles": re.compile(r"(?<!paper)(?<!robot)(pebble|gravel|rubble|debris|rockpile)|(^|\\)landscape\\rocks\\"),
    "wood": re.compile(r"plank|lumber|floorboard|pallet|wood\w*(debris|rubble|pile|scrap|broken)|(debris|rubble)\w*wood"),
    "metal": re.compile(r"sheetmetal|scrapmetal|tincan|hubcap|metal\w*(debris|rubble|pile|scrap)|(debris|rubble|scrap|junkpile)\w*metal|synthdead"),
    "glass": re.compile(r"shards|glass\w*(debris|broken|pile)|(debris|broken)\w*glass|bottlepile"),
    "trash": re.compile(r"(?<!can)trash(?!can)|litter(?!box)|garbage|paper(debris|pile|scatter)|cardboard\w*(debris|pile)"),
    # Corpses and butchery lying about.
    "meat": re.compile(r"deadfish|fishdead|corpse|carcass|whalebeached|meatbag|butchermeat|creatureparts\\meat|synthdead"
                       r"|supermutantdead|skeletonwithmeat|taxidermy"),
}


def game_data_dir():
    import winreg
    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                        r"SOFTWARE\WOW6432Node\Bethesda Softworks\Fallout4") as key:
        return Path(winreg.QueryValueEx(key, "Installed Path")[0]) / "Data"


def find_file(archives, path, folder):
    """Resolve a record's path to an archive entry; records vary in prefix and extension."""
    name = path.lower().replace("/", "\\").lstrip("\\")
    if name.startswith("data\\"):
        name = name[5:]
    if not name.startswith(folder + "\\"):
        name = folder + "\\" + name
    if name in archives:
        return name
    if folder == "sound":
        stem = name.rsplit(".", 1)[0]
        for ext in (".xwm", ".wav"):
            if stem + ext in archives:
                return stem + ext
    return None


def surface(data):
    """A BGSM's normal and smooth-specular maps, specular strength and smoothness. None for another
    kind of material."""
    first = re.search(rb"[ -~]+\.dds\0", data, re.IGNORECASE)
    if data[:4] != b"BGSM" or struct.unpack_from("<I", data, 4)[0] != 2 or not first:
        return None
    at, textures = first.start() - 4, []
    for _ in range(9):
        length = struct.unpack_from("<I", data, at)[0]
        textures.append(data[at + 4:at + 4 + length].split(b"\0")[0].decode("cp1252"))
        at += 4 + length
    at += 15  # alpha, rim, back light and subsurface settings
    enabled, _red, _green, _blue, strength, smoothness = struct.unpack_from("<?5f", data, at)
    return {"normal": textures[1], "spec": textures[2], "specular": strength if enabled else 0.0,
            "smoothness": smoothness}


def build_catalog(data_dir, archives):
    meshes, sounds, scols = {}, {}, {}
    placements = Counter()
    for plugin in PLUGINS:
        path = data_dir / f"{plugin}.esm"
        if not path.exists():
            continue
        print(f"reading {path.name} ...", flush=True)
        load_order = masters(path) + [path.name]

        def key(form_id):
            index = min(form_id >> 24, len(load_order) - 1)
            return load_order[index], form_id & 0xFFFFFF

        for kind, form_id, body in records(path, {b"STAT", b"SCOL", b"TREE", b"FLOR", b"MSTT", b"CONT", b"SNDR", b"REFR"}):
            if kind == b"REFR":
                for sub, value in subrecords(body):
                    if sub == b"NAME":
                        placements[key(struct.unpack("<I", value)[0])] += 1
                        break
                continue
            fields = list(subrecords(body))
            values = dict(fields)
            edid = zstring(values.get(b"EDID", b""))
            if kind == b"SNDR":
                files = [zstring(v) for k, v in fields if k == b"ANAM"]
                files = [f for f in (find_file(archives, p, "sound") for p in files) if f]
                if files:
                    sounds[key(form_id)] = {"edid": edid, "files": files}
            elif kind == b"SCOL":
                parts, current = [], None
                for sub, value in fields:
                    if sub == b"ONAM":
                        current = key(struct.unpack_from("<I", value)[0])
                    elif sub == b"DATA" and current:
                        parts.append((current, len(value) // 28))
                scols[key(form_id)] = parts
            elif b"MODL" in values:
                model = zstring(values[b"MODL"]).lower().replace("/", "\\")
                under = [name for name, pattern in UNDERFOOT.items() if pattern.search(model)]
                if (kind in (b"TREE", b"FLOR") or VEGETATION.search(model) or under) and not model.startswith("lod\\"):
                    meshes[key(form_id)] = {"edid": edid, "type": kind.decode(), "model": model, "under": under}

    # A part placed through a static collection counts once per copy per placed collection.
    in_collections = Counter()
    for scol, parts in scols.items():
        for part, copies in parts:
            in_collections[part] += copies * placements[scol]

    by_model = {}
    for form, mesh in meshes.items():
        if not find_file(archives, mesh["model"], "meshes"):
            continue
        entry = by_model.setdefault(mesh["model"], {"model": mesh["model"], "under": mesh["under"], "forms": [],
                                                    "placed": 0, "grouped": 0})
        entry["forms"].append({"plugin": form[0], "formID": f"{form[1]:06X}", "edid": mesh["edid"], "type": mesh["type"]})
        entry["placed"] += placements[form]
        entry["grouped"] += in_collections[form]

    out_sounds, used = [], set()
    for form, sound in sounds.items():
        used.update(sound["files"])
        out_sounds.append({"id": f"{form[0]}|{form[1]:06X}", "plugin": form[0], "formID": f"{form[1]:06X}", **sound})
    for name in archives.files:
        if name.startswith("sound\\fx\\") and name not in used and name.endswith((".xwm", ".wav")):
            out_sounds.append({"id": name, "plugin": "", "formID": "", "edid": "", "files": [name]})
    return {"meshes": sorted(by_model.values(), key=lambda m: m["model"]),
            "sounds": sorted(out_sounds, key=lambda s: (s["edid"] or s["id"]).lower())}


def hull(points):
    """Convex hull of 2D points (monotone chain)."""
    points = sorted(set(points))
    if len(points) < 3:
        return points

    def half(sequence):
        out = []
        for p in sequence:
            while len(out) > 1 and ((out[-1][0] - out[-2][0]) * (p[1] - out[-2][1])
                                    <= (out[-1][1] - out[-2][1]) * (p[0] - out[-2][0])):
                out.pop()
            out.append(p)
        return out[:-1]

    return half(points) + half(reversed(points))


def fit_box(points):
    """Smallest ground rectangle around the points; `angle` is the long side, degrees from +X."""
    outline = hull([(x, y) for x, y in points]) or [(0, 0)]
    best = None
    for degrees in range(180):
        c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
        along = [x * c + y * s for x, y in outline]
        across = [y * c - x * s for x, y in outline]
        length, width = max(along) - min(along), max(across) - min(across)
        if length >= width and (best is None or length * width < best[0]):
            u, v = (max(along) + min(along)) / 2, (max(across) + min(across)) / 2
            best = (length * width, {"boxX": round(u * c - v * s), "boxY": round(u * s + v * c),
                                     "length": round(length), "width": round(width), "angle": degrees})
    return best[1]


def dimensions(shapes):
    """Default sizes in game units: overall height, reach at walking height, and trunk radius."""
    points = [p for shape in shapes for p in shape["positions"]]
    if not points:
        return {"radius": 0, "height": 0, "trunkRadius": 0, "box": fit_box([]), "elongated": False}
    reach = [(x * x + y * y) ** 0.5 for x, y, z in points if z <= 128]
    trunk = sorted((x * x + y * y) ** 0.5 for x, y, z in points if 10 <= z <= 110)
    box = fit_box([(x, y) for x, y, z in points if z <= 128] or [(x, y) for x, y, z in points])
    return {"box": box,
            "elongated": box["length"] >= 1.5 * max(box["width"], 1),
            "radius": round(max(reach or [(x * x + y * y) ** 0.5 for x, y, z in points])),
            "height": round(max(0, max(z for x, y, z in points))),
            # The median ignores the few low branches that stick far out.
            "trunkRadius": round(trunk[len(trunk) // 2]) if trunk else 0}


class Picker:
    def __init__(self):
        data_dir = game_data_dir()
        stems = PLUGINS + [f"{p} - {s}" for p in PLUGINS for s in ("Main", "Meshes", "MeshesExtra", "Sounds", "Materials", "Interface")]
        paths = [data_dir / f"{s}.ba2" for s in stems]
        paths += [p for plugin in PLUGINS for p in sorted(data_dir.glob(f"{plugin} - Textures*.ba2"))]
        print("indexing archives ...", flush=True)
        self.archives = Archives(paths)
        self.catalog = build_catalog(data_dir, self.archives)
        self.lock = threading.Lock()
        self.data_dir, self.cells, self.cell_lock = data_dir, None, threading.Lock()
        print("measuring meshes ...", flush=True)
        for mesh in self.catalog["meshes"]:
            try:
                name = find_file(self.archives, mesh["model"], "meshes")
                mesh.update(dimensions(parse_nif(self.archives.read(name))))
            except Exception as e:  # one unreadable mesh must not stop the picker
                print(f"{mesh['model']}: {e!r}", file=sys.stderr, flush=True)
                mesh.update(dimensions([]))
        print(f"{len(self.catalog['meshes'])} meshes, {len(self.catalog['sounds'])} sounds", flush=True)

    def cached(self, name, suffix, make):
        CACHE.mkdir(parents=True, exist_ok=True)
        target = CACHE / (sha1(name.encode()).hexdigest() + suffix)
        with self.lock:
            if not target.exists():
                target.write_bytes(make())
        return target.read_bytes()

    def cell_data(self):
        with self.cell_lock:  # read on first use: the meshes page doesn't need it
            if not self.cells:
                self.cells = Cells(self.data_dir, PLUGINS, self.archives)
        return self.cells

    def mesh(self, model, swap=""):
        name = find_file(self.archives, model, "meshes")
        if not name:
            raise KeyError(model)
        swaps = self.cell_data().swaps.get(swap, {}) if swap else {}
        shapes = []
        for shape in parse_nif(self.archives.read(name)):
            material = swaps.get(material_name(shape["material"]), shape["material"])
            texture = self.material_texture(material) or find_file(self.archives, shape["texture"] or "-", "textures")
            shapes.append({**self.surface_of(material),
                           "positions": [round(c, 2) for p in shape["positions"] for c in p],
                           "uvs": [round(c, 4) for p in shape["uvs"] for c in p],
                           "indices": shape["indices"], "texture": texture})
        # Effect-shader overlays have no diffuse map and would preview as solid grey cards.
        return [s for s in shapes if s["texture"]] or shapes

    def material_file(self, material):
        name = material.lower().replace("/", "\\")
        at = name.find("materials\\")
        return find_file(self.archives, name[at:] if at >= 0 else name, "materials") if name else None

    def surface_of(self, material):
        name = self.material_file(material or "")
        found = surface(self.archives.read(name)) if name else None
        if not found:
            return {}
        for map_name in ("normal", "spec"):
            found[map_name] = find_file(self.archives, found[map_name] or "-", "textures")
        return found

    def material_texture(self, material):
        name = self.material_file(material or "")
        if not name:
            return None
        # The diffuse map is the first texture path in a BGSM or BGEM.
        match = re.search(rb"[ -~]+?\.dds", self.archives.read(name), re.IGNORECASE)
        return find_file(self.archives, match.group().decode(), "textures") if match else None

    def texture(self, name):
        def make():
            from PIL import Image
            image = Image.open(io.BytesIO(self.archives.read(name))).convert("RGBA")
            image.thumbnail((512, 512))
            out = io.BytesIO()
            image.save(out, "PNG")
            return out.getvalue()
        return self.cached(name, ".png", make)

    def sound(self, name):
        def make():
            source = CACHE / (sha1(name.encode()).hexdigest() + Path(name).suffix + ".src")
            source.write_bytes(self.archives.read(name))
            try:
                return subprocess.run(["ffmpeg", "-v", "error", "-i", str(source), "-f", "wav", "-acodec", "pcm_s16le", "-"],
                                      check=True, capture_output=True).stdout
            finally:
                source.unlink()
        return self.cached(name, ".wav", make)


def handler_for(picker, port):
    hosts = {f"127.0.0.1:{port}", f"localhost:{port}"}

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def reply(self, body, content_type, status=200):
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def json(self, value, status=200):
            self.reply(json.dumps(value).encode(), "application/json", status)

        def do_GET(self):
            url = urlparse(self.path)
            name = parse_qs(url.query).get("p", [""])[0]
            try:
                if self.headers.get("Host") not in hosts:
                    self.json({"error": "forbidden"}, 403)
                elif url.path == "/":
                    self.reply((HERE / "index.html").read_bytes(), "text/html; charset=utf-8")
                elif url.path == "/api/catalog":
                    self.json(picker.catalog)
                elif url.path == "/api/picks":
                    self.json(json.loads(PICKS.read_text("utf-8")) if PICKS.exists() else {})
                elif url.path == "/api/mesh":
                    self.json(picker.mesh(name, parse_qs(url.query).get("swap", [""])[0]))
                elif url.path == "/cells":
                    self.reply((HERE / "cells.html").read_bytes(), "text/html; charset=utf-8")
                elif url.path == "/api/cells":
                    self.json({"cells": picker.cell_data().list(),
                               "picks": json.loads(CELLS.read_text("utf-8")) if CELLS.exists() else {}})
                elif url.path == "/api/cell":
                    self.json(picker.cell_data().contents(name))
                elif url.path == "/texture":
                    self.reply(picker.texture(name), "image/png")
                elif url.path == "/sound":
                    self.reply(picker.sound(name), "audio/wav")
                else:
                    self.json({"error": "not found"}, 404)
            except Exception as e:  # show the reason in the page instead of dropping the connection
                print(f"{self.path}: {e!r}", file=sys.stderr, flush=True)
                self.json({"error": repr(e)}, 500)

        def do_POST(self):
            # JSON-only and same-host, so another web page can't write the picks file.
            target = {"/api/picks": PICKS, "/api/cells": CELLS}.get(self.path)
            if (self.headers.get("Host") not in hosts or not target
                    or self.headers.get("Content-Type") != "application/json"):
                return self.json({"error": "forbidden"}, 403)
            picks = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            target.parent.mkdir(exist_ok=True)
            temp = target.with_suffix(".tmp")
            temp.write_text(json.dumps(picks, indent=2, sort_keys=True) + "\n", "utf-8")
            temp.replace(target)
            self.json({"ok": True})

    return Handler


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("--port", type=int, default=8777)
    args.add_argument("--no-browser", action="store_true")
    args = args.parse_args()
    picker = Picker()
    server = ThreadingHTTPServer(("127.0.0.1", args.port), handler_for(picker, args.port))
    url = f"http://localhost:{args.port}/"
    print(f"picker ready at {url}  (Ctrl+C to stop)", flush=True)
    if not args.no_browser:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
