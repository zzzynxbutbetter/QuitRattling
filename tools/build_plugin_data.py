"""Turns data/foliage_picks.json into what the plugin loads in game.

    python tools/build_plugin_data.py

Writes the sounds (levelled copies of the picked vanilla files, and loops made from them), a light
plugin with one descriptor per role, the mesh list and the settings file into the MO2 mod folder
$XSE_FO4_MODS_PATH/QuitRattling, or build/plugin-data without that variable. Needs ffmpeg and numpy.
"""
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent / "foliage-picker"))
from gamedata import Archives, records, subrecords, zstring  # noqa: E402
from serve import PICKS, PLUGINS, REPO, find_file, game_data_dir  # noqa: E402

# Vanilla footstep descriptors whose category and output model are copied: the player's is not
# positioned in the world, the NPC one is.
PLAYER_TEMPLATE = "FSTPlayerDirtLeavesRun"
NPC_TEMPLATE = "FSTNPCBushCollisionTestWalk"
FIRST_ID = 0x800
NPC_OFFSET = 0x20  # an NPC descriptor's ID is the player's plus this

RATE = 44100
PEAK = 10 ** (-3 / 20)  # every one-shot file is levelled to this
LOOP_SECONDS = 9
LOOP_VARIANTS = 6
STRETCH = 0.14  # each piece plays up to this much faster or slower, which shifts its pitch with it
# Looping roles, and the seconds between the overlapping pieces that make them.
# For each: grain length in seconds, level (dB RMS), and the frequency below which it is cut, which
# removes the footfall thud under the leaves.
LOOPS = {"RustleLight": (0.18, -28, 350), "RustleHeavy": (0.13, -21, 180)}
GRAIN_OVERLAP = 6  # grains sounding at once
# One-shots with few files are also written played slower and faster.
SPEEDS = {"ClothUp": (0.93, 1.0, 1.08), "ClothDown": (0.93, 1.0, 1.08)}

# Order fixes each record's form ID and must match the Sound enum in src/Sounds.h.
SOUNDS = ["ClothUp", "ClothDown", "GearMetal", "RustleLight", "RustleHeavy", "LeavesAbove",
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
            elif role in ("gearMetal", "rustleLight", "rustleHeavy", "leavesAbove", "stickSnap"):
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


def decode(data):
    """Any sound file's bytes as mono float samples."""
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / "in"
        source.write_bytes(data)
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(source), "-f", "f32le", "-ac", "1",
                              "-ar", str(RATE), "-"], check=True, capture_output=True).stdout
    return np.frombuffer(raw, np.float32).astype(np.float64)


def high_pass(samples, cutoff):
    spectrum = np.fft.rfft(samples)
    frequency = np.fft.rfftfreq(len(samples), 1 / RATE)
    return np.fft.irfft(spectrum * np.clip(frequency / cutoff, 0, 1) ** 2, len(samples))


def resample(samples, speed):
    return np.interp(np.arange(0, len(samples) - 1, speed), np.arange(len(samples)), samples)


def envelope(samples, seconds):
    size = int(RATE * seconds)
    return np.sqrt(np.convolve(samples ** 2, np.ones(size) / size, "same"))


def material(clip, cutoff):
    """The sustained part of a clip with its hits evened out, and where a grain may start."""
    clip = high_pass(clip, cutoff)
    level = envelope(clip, 0.03)
    top = level.max()
    return clip / (level + 0.1 * top) ** 0.75, np.nonzero(level > 0.2 * top)[0]


def loop(clips, settings, seed):
    """A seamless, even rustle: many short, overlapping grains of the clips laid around a circle, so
    that no single clip is heard as an event of its own."""
    length, level, cutoff = settings
    random = np.random.default_rng(seed)
    sources = [material(clip, cutoff) for clip in clips]
    out = np.zeros(RATE * LOOP_SECONDS)
    size = int(RATE * length)
    window = np.hanning(size)
    for position in range(0, len(out), size // GRAIN_OVERLAP):
        clip, starts = sources[random.integers(len(sources))]
        speed = random.uniform(1 - STRETCH, 1 + STRETCH)
        start = random.choice(starts)
        grain = resample(clip[start:start + int(size * speed) + 2], speed)[:size]
        grain = np.pad(grain, (0, size - len(grain)))
        jitter = position + random.integers(size // GRAIN_OVERLAP)
        np.add.at(out, (jitter + np.arange(size)) % len(out), grain * window * random.uniform(0.7, 1.0))
    # A slow swell, a few dB either way, like brushing through more and less of it.
    points = 2 * LOOP_SECONDS
    swell = np.interp(np.arange(len(out)) * points / len(out), np.arange(points + 1),
                      np.resize(random.uniform(-3, 3, points), points + 1))
    out *= 10 ** (swell / 20)
    out *= 10 ** (level / 20) / np.sqrt(np.mean(out ** 2))
    return PEAK * np.tanh(out / PEAK)  # soft limit


def trim_start(clip):
    """Drop the silence before a sound, so it lands on the movement that triggers it."""
    first = np.nonzero(np.abs(clip) > 0.05 * np.abs(clip).max())[0][0]
    return clip[max(first - RATE // 100, 0):]


def write_wav(path, samples):
    with wave.open(str(path), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes((np.clip(samples, -1, 1) * 32767).astype("<i2").tobytes())


def make_audio(out, archives, folder):
    """Write each role's sounds under Sound/FX/QuitRattling and return their names."""
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    made = {}
    for name in SOUNDS:
        clips = [decode(archives.read(find_file(archives, f, "sound"))) for f in out[name]]
        clips = [c for c in clips if len(c) and np.abs(c).max() > 0]
        if not clips:
            made[name] = []
        elif name in LOOPS:
            made[name] = [loop(clips, LOOPS[name], seed) for seed in range(LOOP_VARIANTS)]
        else:
            made[name] = [resample(trim_start(c), speed) * (PEAK / np.abs(c).max())
                          for c in clips for speed in SPEEDS.get(name, (1.0,))]
        for i, samples in enumerate(made[name]):
            write_wav(folder / f"{name}_{i}.wav", samples)
        made[name] = [f"{name}_{i}.wav" for i in range(len(made[name]))]
    return made


def subrecord(kind, value):
    return kind + struct.pack("<H", len(value)) + value


def record(kind, form_id, body, flags=0):
    return kind + struct.pack("<IIIIHH", len(body), flags, form_id, 0, 131, 0) + body


def template_fields(data_dir):
    found = {}
    for _, _, body in records(data_dir / "Fallout4.esm", {b"SNDR"}):
        fields = list(subrecords(body))
        edid = zstring(dict(fields).get(b"EDID", b""))
        if edid in (PLAYER_TEMPLATE, NPC_TEMPLATE):
            found[edid] = [(k, v) for k, v in fields if k not in (b"EDID", b"ANAM", b"LNAM", b"BNAM")]
    return found[PLAYER_TEMPLATE], found[NPC_TEMPLATE]


def plugin(made, templates):
    sounds = []
    for offset, suffix, template in zip((0, NPC_OFFSET), ("", "_NPC"), templates):
        for index, name in enumerate(SOUNDS):
            if not made[name]:
                continue  # the plugin treats a missing record as a silent role
            body = subrecord(b"EDID", f"QR_{name}{suffix}".encode() + b"\0")
            paths = b"".join(subrecord(b"ANAM", f"data\\Sound\\FX\\QuitRattling\\{f}".encode() + b"\0")
                             for f in made[name])
            for kind, value in template:
                body += subrecord(kind, value)
                if kind == b"GNAM":  # vanilla order: CNAM, GNAM, then the files
                    body += paths
            looping = name in LOOPS
            body += subrecord(b"LNAM", bytes((0, 8 if looping else 0, 0, 0)))
            # Frequency shift and variance, priority, volume variance, attenuation.
            body += subrecord(b"BNAM", struct.pack("<bBBBH", 0, 0 if looping else 5, 128, 0 if looping else 2, 0))
            sounds.append(record(b"SNDR", 0x01000000 | (FIRST_ID + offset + index), body))
    content = b"".join(sounds)
    group = b"GRUP" + struct.pack("<I4sIII", 24 + len(content), b"SNDR", 0, 0, 0) + content
    header = (subrecord(b"HEDR", struct.pack("<fII", 0.95, len(sounds) + 1, FIRST_ID + 2 * NPC_OFFSET))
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
    made = make_audio(out, archives, target / "Sound" / "FX" / "QuitRattling")
    (target / "QuitRattling.esl").write_bytes(plugin(made, template_fields(data_dir)))
    (plugins / "QuitRattling_meshes.tsv").write_text(mesh_list(picks), "utf-8", newline="\n")
    if not (plugins / "QuitRattling.ini").exists():  # keep the user's edits
        shutil.copy(REPO / "data" / "QuitRattling.ini", plugins / "QuitRattling.ini")
    print(f"wrote {target}")


if __name__ == "__main__":
    main()
