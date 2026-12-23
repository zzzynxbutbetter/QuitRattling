"""Turns data/foliage_picks.json into what the plugin loads in game.

    python tools/build_plugin_data.py

Writes QuitRattling.esl (one sound descriptor per role, listing the picked vanilla files by path, so
no game audio is copied), the mesh list and the settings file into the MO2 mod folder
$XSE_FO4_MODS_PATH/QuitRattling, or build/plugin-data without that variable.
"""
import json
import os
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "foliage-picker"))
from gamedata import Archives, records, subrecords, zstring  # noqa: E402
from serve import PICKS, PLUGINS, REPO, find_file, game_data_dir  # noqa: E402

# A vanilla footstep descriptor that already plays in 3D for NPCs; its category, output model and
# pitch/volume variance are copied into every descriptor written here.
TEMPLATE = "FSTNPCBushCollisionTestWalk"
FIRST_ID = 0x800

# Order fixes each record's form ID and must match the Sound enum in src/Sounds.h.
SOUNDS = ["ClothUp", "ClothDown", "GearLeather", "GearMetal", "RustleLight", "RustleHeavy", "LeavesAbove",
          "StickSnap", "HitConcreteWalk", "HitConcreteRun", "HitConcreteSprint", "HitWoodWalk",
          "HitWoodRun", "HitWoodSprint", "HitMetalLight", "HitMetalHeavy"]


def tier(name):
    name = name.lower()
    for word in ("sprint", "run", "walk"):
        if word in name:
            return word.title()
    return None


def collect(picks):
    """Role files for every output sound, taken from the picks."""
    out = {name: [] for name in SOUNDS}
    for key, pick in picks["sounds"].items():
        files = pick.get("files") or [key]
        names = " ".join(files) + " " + pick.get("edid", "")
        for role in pick.get("roles", []):
            if role == "clothMove":
                out["ClothDown" if "down" in names.lower() else "ClothUp"] += files
            elif role in ("gearLeather", "gearMetal", "rustleLight", "rustleHeavy", "leavesAbove", "stickSnap"):
                out[role[0].upper() + role[1:]] += files
            elif role in ("hitConcrete", "hitWood"):
                out[role[0].upper() + role[1:] + (tier(names) or "Run")] += files
            elif role == "hitMetal":
                heavy = pick.get("edid", "").endswith("H")
                out["HitMetalHeavy" if heavy else "HitMetalLight"] += files
    return {name: sorted(set(files)) for name, files in out.items()}


def walk_fallbacks(out, archives):
    """Nobody picked walk samples, so take the walk files beside the picked run files."""
    for surface, folder in (("Concrete", "stonesolid"), ("Wood", "wood")):
        walk = f"Hit{surface}Walk"
        if not out[walk]:
            prefix = f"sound\\fx\\fst\\player\\{folder}\\"
            out[walk] = sorted(n for n in archives.files if n.startswith(prefix) and "walk" in n.rsplit("\\", 1)[1])[:6]
    for name, other in (("HitMetalHeavy", "HitMetalLight"), ("HitMetalLight", "HitMetalHeavy"),
                        ("HitConcreteWalk", "HitConcreteRun"), ("HitWoodWalk", "HitWoodRun"),
                        ("ClothUp", "ClothDown"), ("ClothDown", "ClothUp")):
        if not out[name]:
            out[name] = out[other]


def subrecord(kind, value):
    return kind + struct.pack("<H", len(value)) + value


def record(kind, form_id, body, flags=0):
    return kind + struct.pack("<IIIIHH", len(body), flags, form_id, 0, 131, 0) + body


def template_fields(data_dir):
    for _, _, body in records(data_dir / "Fallout4.esm", {b"SNDR"}):
        fields = list(subrecords(body))
        if zstring(dict(fields).get(b"EDID", b"")) == TEMPLATE:
            return [(k, v) for k, v in fields if k not in (b"EDID", b"ANAM")]
    raise SystemExit(f"{TEMPLATE} not found in Fallout4.esm")


def plugin(out, template):
    sounds = []
    for index, name in enumerate(SOUNDS):
        if not out[name]:
            continue  # the plugin treats a missing record as a silent role
        body = subrecord(b"EDID", f"QR_{name}".encode() + b"\0")
        paths = b"".join(subrecord(b"ANAM", ("data\\" + f.rsplit(".", 1)[0] + ".wav").encode("cp1252") + b"\0")
                         for f in out[name])
        for kind, value in template:
            body += subrecord(kind, value)
            if kind == b"GNAM":  # vanilla order: CNAM, GNAM, then the files
                body += paths
        sounds.append(record(b"SNDR", 0x01000000 | (FIRST_ID + index), body))
    content = b"".join(sounds)
    group = b"GRUP" + struct.pack("<I4sIII", 24 + len(content), b"SNDR", 0, 0, 0) + content
    header = (subrecord(b"HEDR", struct.pack("<fII", 0.95, len(sounds) + 1, FIRST_ID + len(SOUNDS)))
              + subrecord(b"CNAM", b"zzzynxbutbetter\0")
              + subrecord(b"MAST", b"Fallout4.esm\0") + subrecord(b"DATA", bytes(8)))
    return record(b"TES4", 0, header, flags=0x200) + group  # 0x200: light plugin


def mesh_list(picks):
    lines = ["# model\tdensity\ttrunk\toverhead\tsnap\tshape\tradius\ttrunkRadius\theight\tboxX\tboxY\tlength\twidth\tangle"]
    for model, pick in sorted(picks["meshes"].items()):
        density = pick.get("density", "none")
        if density == "none" and not (pick.get("trunk") or pick.get("overhead") or pick.get("snap")):
            continue
        values = [model, density, *(int(bool(pick.get(k))) for k in ("trunk", "overhead", "snap")),
                  pick.get("shape", "cylinder"),
                  *(pick.get(k, 0) for k in ("radius", "trunkRadius", "height", "boxX", "boxY", "length", "width", "angle"))]
        lines.append("\t".join(str(v) for v in values))
    return "\n".join(lines) + "\n"


def main():
    picks = json.loads(PICKS.read_text("utf-8"))
    data_dir = game_data_dir()
    archives = Archives([data_dir / f"{p} - {s}.ba2" for p in PLUGINS for s in ("Main", "Sounds")])
    out = collect(picks)
    walk_fallbacks(out, archives)
    for name in SOUNDS:
        missing = [f for f in out[name] if not find_file(archives, f, "sound")]
        out[name] = [f for f in out[name] if f not in missing]
        print(f"{name:18} {len(out[name]):3} files" + (f"  (skipped missing: {missing})" if missing else ""))

    mods = os.environ.get("XSE_FO4_MODS_PATH")
    target = Path(mods) / "QuitRattling" if mods else REPO / "build" / "plugin-data"
    plugins = target / "F4SE" / "Plugins"
    plugins.mkdir(parents=True, exist_ok=True)
    (target / "QuitRattling.esl").write_bytes(plugin(out, template_fields(data_dir)))
    (plugins / "QuitRattling_meshes.tsv").write_text(mesh_list(picks), "utf-8", newline="\n")
    if not (plugins / "QuitRattling.ini").exists():  # keep the user's edits
        shutil.copy(REPO / "data" / "QuitRattling.ini", plugins / "QuitRattling.ini")
    print(f"wrote {target}")


if __name__ == "__main__":
    main()
