"""Turns data/foliage_picks.json into what the plugin loads in game.

    python tools/build_plugin_data.py
    python tools/build_plugin_data.py --audition   # only loop samples, into build/audition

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
# Short and many: the plugin swaps to another one every second or so, always from its start.
LOOP_SECONDS = 3
LOOP_VARIANTS = 16
# Looping roles. For each: level (dB RMS), the frequency below which it is cut, which removes the
# footfall thud under the leaves, leaf contacts per second (not "smooth") and how many stretches
# overlap ("smooth"); fewer than these was heard as sparse, single events.
LOOPS = {"RustleLight": (-29, 350, 5, 7), "RustleHeavy": (-22, 180, 9, 7)}
# How loops are made: "crackle", "smooth" or "sparse". --audition writes a sample of each.
STYLE = "smooth"
# One-shots with few files are also written played slower and faster.
SPEEDS = {"ClothUp": (0.93, 1.0, 1.08), "ClothDown": (0.93, 1.0, 1.08), "ClothMove": (0.92, 1.0, 1.09)}
# Roles for steps: the source role's files, stretched to this share of their tempo and faded in and
# out, so that one step's sound runs into the next.
STEPS = {"ClothMove": 0.6, "GearMove": 1.0}  # stretched clicks sound doubled

# Order fixes each record's form ID and must match the Sound enum in src/Sounds.h.
SOUNDS = ["ClothUp", "ClothDown", "GearMetal", "RustleLight", "RustleHeavy", "LeavesAbove",
          "StickSnap", "HitConcreteWalk", "HitConcreteRun", "HitConcreteSprint", "HitWoodWalk",
          "HitWoodRun", "HitWoodSprint", "HitMetalLight", "HitMetalHeavy", "ClothMove", "GearMove"]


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
    out["ClothMove"] = out["ClothUp"] + [f for f in out["ClothDown"] if f not in out["ClothUp"]]
    out["GearMove"] = out["GearMetal"]


def decode(data, tempo=1.0):
    """Any sound file's bytes as mono float samples, stretched in time without a change of pitch."""
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / "in"
        source.write_bytes(data)
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(source), "-f", "f32le", "-ac", "1",
                              *(["-af", f"rubberband=tempo={tempo}:transients=smooth:detector=soft"] if tempo != 1 else []), "-ar", str(RATE), "-"], check=True, capture_output=True).stdout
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


def soften(clip):
    """Fade in and out, so that a step's sound has no start or end of its own."""
    rise = min(int(RATE * 0.09), len(clip) // 4)
    fall = len(clip) // 2
    out = clip.copy()
    out[:rise] *= np.sin(np.linspace(0, np.pi / 2, rise)) ** 2
    out[-fall:] *= np.cos(np.linspace(0, np.pi / 2, fall)) ** 2
    return out


def material(clip, cutoff):
    """A clip without its thud, where its sound is, and where something in it starts."""
    clip = high_pass(clip, cutoff)
    level = envelope(clip, 0.02)
    sounding = np.nonzero(level > 0.2 * level.max())[0]
    rise = np.maximum(level[RATE // 50:] - level[:-RATE // 50], 0)
    onsets = np.nonzero(rise > 0.35 * rise.max())[0][::200]
    return clip / np.sqrt(np.mean(clip ** 2)), sounding, onsets if len(onsets) else sounding


def lay(out, position, grain):
    """Add a grain to a loop, wrapping at its end."""
    np.add.at(out, (position + np.arange(len(grain))) % len(out), grain)


def bed(random, sources, length, overlap):
    """Long overlapping stretches of the clips: an even layer with no events."""
    out = np.zeros(RATE * LOOP_SECONDS)
    size = int(RATE * length)
    window = np.hanning(size)
    for position in range(0, len(out), size // overlap):
        clip, sounding, _ = sources[random.integers(len(sources))]
        speed = random.uniform(0.9, 1.1)
        start = max(random.choice(sounding) - size // 3, 0)
        grain = resample(clip[start:start + int(size * speed) + 2], speed)[:size]
        grain = np.pad(grain, (0, size - len(grain)))
        lay(out, position + random.integers(size // overlap), grain * window)
    return out / np.sqrt(np.mean(out ** 2))


def contacts(random, sources, per_second):
    """Single brushes and snaps of leaves and twigs, unevenly spaced."""
    out = np.zeros(RATE * LOOP_SECONDS)
    position = 0.0
    while position < LOOP_SECONDS:
        clip, _, onsets = sources[random.integers(len(sources))]
        size = int(RATE * random.uniform(0.07, 0.25))
        speed = random.uniform(0.85, 1.2)
        start = max(random.choice(onsets) - RATE // 200, 0)
        grain = resample(clip[start:start + int(size * speed) + 2], speed)[:size]
        fade = np.minimum(np.arange(len(grain)) / (RATE * 0.008), 1) * np.cos(np.linspace(0, np.pi / 2, len(grain))) ** 2
        lay(out, int(position * RATE), grain * fade * 10 ** (random.uniform(-10, 0) / 20))
        position += random.exponential(1 / per_second)
    return out / np.sqrt(np.mean(out ** 2))


def loop(clips, settings, seed, style=STYLE):
    """A seamless rustle built from pieces of the clips."""
    level, cutoff, per_second, overlap = settings
    random = np.random.default_rng(seed)
    sources = [material(clip, cutoff) for clip in clips]
    if style == "smooth":
        out = bed(random, sources, 0.9, overlap)
    elif style == "sparse":
        out = contacts(random, sources, per_second * 1.4)
    else:  # a quiet bed with the contacts standing out of it
        out = 0.35 * bed(random, sources, 0.6, 4) + contacts(random, sources, per_second)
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
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("*.wav"):  # not the folder itself, which may be open in Explorer
        old.unlink()
    made = {}
    for name in SOUNDS:
        clips = [decode(archives.read(find_file(archives, f, "sound")), STEPS.get(name, 1.0)) for f in out[name]]
        clips = [c for c in clips if len(c) and np.abs(c).max() > 0]
        if not clips:
            made[name] = []
        elif name in LOOPS:
            made[name] = [loop(clips, LOOPS[name], seed) for seed in range(LOOP_VARIANTS)]
        else:
            shape = soften if name in STEPS else (lambda c: c)
            made[name] = [shape(resample(trim_start(c), speed)) * (PEAK / np.abs(c).max())
                          for c in clips for speed in SPEEDS.get(name, (1.0,))]
        for i, samples in enumerate(made[name]):
            write_wav(folder / f"{name}_{i}.wav", samples)
        made[name] = [f"{name}_{i}.wav" for i in range(len(made[name]))]
    return made


def audition(out, archives, folder):
    """One file per loop and style, to choose between by ear."""
    folder.mkdir(parents=True, exist_ok=True)
    for name, settings in LOOPS.items():
        clips = [decode(archives.read(find_file(archives, f, "sound"))) for f in out[name]]
        for style in ("crackle", "smooth", "sparse"):
            write_wav(folder / f"{name}_{style}.wav", loop(clips, settings, 0, style))
    print(f"wrote {folder}")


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
    if "--audition" in sys.argv:
        audition(out, archives, REPO / "build" / "audition")
        return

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
