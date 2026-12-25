"""Turns data/foliage_picks.json into what the plugin loads in game.

    python tools/build_plugin_data.py
    python tools/build_plugin_data.py --audition   # only cloth loop samples, into build/audition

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
NPC_OFFSET = 0x40  # an NPC descriptor's ID is the player's plus this
# Output models (Fallout4.esm) for positional sounds that must carry further than the template's
# 150 to 1500 units. SOMMono03000: full to 600, gone at 3000.
FAR_OUTPUT = 0x000ABEF3  # for LEAF_TAKES

RATE = 44100
PEAK = 10 ** (-3 / 20)  # every one-shot file is levelled to this
# Looping roles. For each: level (dB RMS), the frequency below which it is cut (removing footfall
# thud), seconds per variant and the number of variants. The plugin swaps variants every second or so,
# always from the start, so they are many and short.
LOOPS = {
    "RustleLight": (-29, 350, 2, 16),
    "RustleHeavy": (-22, 180, 2, 16),
    "ClothMove": (-22, 100, 2, 16),
}
RUSTLE_PIECE = 0.9  # seconds
RUSTLE_OVERLAP = 7  # pieces sounding at once
# Cloth: "tail" or "slow", see CLOTH_STYLES. --audition writes a sample of each.
CLOTH_STYLE = "tail"
# The stir overhead: its length, how many pieces make it and the frequency below which they are cut.
CANOPY_SECONDS = 1.6
CANOPY_PIECES = 4
CANOPY_HIGH_PASS = 500
GLASS = [f"sound\\fx\\ui\\mods\\components\\glass\\ui_mods_components_glass_{i:02}.xwm" for i in range(6, 15)]
# Wood creaks are cut from long, slow ones: pieces of this length, sped up so they sound less ominous.
CREAK_SECONDS = 0.45
CREAK_SPEED = 1.15
CREAK_PIECES = 3  # from each file, at most
# Foot slides: the game has no slide sounds, so each is mixed from continuous friction it does have,
# (file, level) per layer. Length, the share of energy (%) in each of SLIDE_BANDS and the loudness
# over the slide were measured from another game's running slides on the same surface.
SLIDE_BANDS = [0, 150, 300, 600, 1200, 2400, 4800, 9600, 22050]
SWEEP = "npc\\human\\sweep\\npc_human_sweep_"
ROCKFALL = "amb\\interiors\\cave\\amb_int_cave_debris_rockfall_"
SLIDE_SECONDS = 0.3  # running
SPRINT_SLIDE_SECONDS = 0.75
# Tone: kept no brighter than the mod's other sounds, so the highs are turned down.
SLIDE_SHELF = -2  # dB above about 3.5 kHz
SLIDE_TOP = 11000  # Hz; the sources have little above this but codec noise
SLIDES = {
    "SlideConcrete": {"grit": 0.8, "seconds": SLIDE_SECONDS, "bands": [10, 18, 23, 24, 15, 6, 3, 1],
                      "shape": [.11, .57, .61, .49, .39, .26, .21, .13, .08],
                      "layers": [("npc\\deathclaw\\ambush\\npc_deathclaw_ambush_wall_slide_01", 1.0),
                                 ("drs\\drs_warehouse_slide_open_01", 0.5), (SWEEP + "a_01", 0.4)]},
    "SlideWood": {"grit": 0.0, "seconds": SLIDE_SECONDS, "bands": [17, 26, 12, 15, 10, 10, 9, 2],
                  "shape": [.8, .62, .4, .33, .28, .22, .17, .12, .05],
                  "layers": [(SWEEP + "b_01", 1.0), (SWEEP + "b_02", 0.7)],
                  "creak": ("trp\\floorbreak\\trp_floor_wood_creak_", 0.9)},
    "SlideMetal": {"grit": 0.0, "seconds": SLIDE_SECONDS, "bands": [13, 21, 12, 15, 9, 11, 13, 7],
                   "shape": [.69, .67, .4, .27, .25, .21, .19, .12, .06],
                   "layers": [(SWEEP + "a_01", 1.0), ("drs\\drs_metal_jail_slide_open_01", 0.3),
                              ("phy\\generic\\phy_generic_metal_small_h_01", 0.1)]},
    "SlideDirt": {"shelf": -6, "window": (0.55, 1.65),  # seconds of the first layer to use: its ends tick and flutter
                  "grit": 1.0, "seconds": SLIDE_SECONDS, "bands": [12, 5, 6, 17, 11, 8, 20, 22],
                  "shape": [.12, .81, .76, .54, .39, .33, .24, .16, .08],
                  "layers": [("npc\\mirelurkhunter\\npc_mirelurkhunter_digin_01", 1.0),
                             ("phy\\generic\\phy_generic_dirt_medium_h_01", 0.5), (SWEEP + "a_02", 0.5)]},
    "SlideGravel": {"grit": 4.0, "flatten": 0.4, "seconds": SLIDE_SECONDS, "bands": [7, 7, 9, 14, 22, 23, 13, 5],
                    "shape": [.14, .71, .6, .56, .58, .53, .47, .24, .08],
                    "layers": [(ROCKFALL + "01", 1.0), (ROCKFALL + "02", 0.7),
                               ("npc\\deathclaw\\ambush\\npc_deathclaw_ambush_wall_slide_01", 0.3)]},
}
SLIDES.update({"Sprint" + name: {**recipe, "seconds": SPRINT_SLIDE_SECONDS} for name, recipe in list(SLIDES.items())})
SLIDE_VARIANTS = 6
SLIDE_LEVEL = -26  # dB RMS
# The squeak of a sole on a clean floor: a short scuff with the bathroom mirror being wiped, far higher.
SQUEAK_SCUFFS = [SWEEP + "a_01", SWEEP + "a_02"]
SQUEAK_THUD = "phy\\generic\\phy_generic_dirt_medium_h_01"  # only its low end: the weight behind the foot
SQUEAK_SOURCE = "amb\\interiors\\chargenplayerhouse\\amb_int_chargenplayerhousebathroom_mirrorwipe_01"
# The squeaks within it: start and length in seconds, and the pitch each has there.
WIPE_SQUEAKS = [(0.93, 0.23, 538), (0.41, 0.17, 602), (1.47, 0.21, 344), (0.67, 0.12, 430)]
SQUEAK_PITCH = 3300  # Hz, what they are brought to
ROOM_MIX = -8  # dB, the room's level against the dry squeak
CANOPY_LEVEL = -28  # dB RMS over the first second
# Baked-in space around it: when the first and last returns come back, how many there are and their
# level against the dry sound.
REVERB_FIRST = 0.11
REVERB_SECONDS = 0.9
REVERB_RETURNS = 7
REVERB_MIX = -15
CLOTH_STYLES = {"tail": (1.0, 4), "slow": (0.6, 3)}  # playback speed, pieces at once

# Order fixes each record's form ID and must match the Sound enum in src/Sounds.h.
SOUNDS = ["ClothUp", "ClothDown", "GearMetal", "RustleLight", "RustleHeavy",
          "StickSnap", "HitConcreteWalk", "HitConcreteRun", "HitConcreteSprint", "HitWoodWalk",
          "HitWoodRun", "HitWoodSprint", "HitMetalLight", "HitMetalHeavy", "ClothMove", "GearMove",
          "Pebbles", "SlideConcrete", "SlideWood", "SlideMetal", "SlideDirt", "SlideGravel",
          "SlideSmooth",
          "SprintSlideConcrete", "SprintSlideWood", "SprintSlideMetal", "SprintSlideDirt", "SprintSlideGravel",
          "SprintSlideSmooth",
          "WoodDebris", "MetalDebris", "GlassDebris", "Trash", "Meat", "WoodCreak"]
# The game picks among a descriptor's files by itself, so each take of the leaves overhead has its
# own, for the plugin to choose from.
LEAF_TAKES = [f"LeavesAbove{i}" for i in range(1, 9)]
SOUNDS += LEAF_TAKES


def tier(name):
    name = name.lower()
    for word in ("sprint", "run", "walk"):
        if word in name:
            return word.title()
    return None


def collect(picks):
    """Role files for every output sound, taken from the picks."""
    out = {name: [] for name in SOUNDS + ["LeavesAbove"]}
    for key, pick in picks["sounds"].items():
        files = pick.get("files") or [key]
        names = " ".join(files) + " " + pick.get("edid", "")
        for role in pick.get("roles", []):
            if role == "clothMove":
                out["ClothDown" if "down" in names.lower() else "ClothUp"] += files
            elif role in ("gearMetal", "rustleLight", "rustleHeavy", "leavesAbove", "stickSnap",
                          "woodDebris", "metalDebris", "glassDebris", "trash", "meat", "woodCreak"):
                out[role[0].upper() + role[1:]] += files
            elif role == "pebble":
                out["Pebbles"] += files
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
    for name, recipe in SLIDES.items():
        out[name] = []
        for path, _ in recipe["layers"]:
            found = sorted(n for n in archives.files if n.startswith("sound\\fx\\" + path))
            if not found:
                raise SystemExit(f"{name}: nothing matches {path}")
            out[name].append(found[0])
        if "creak" in recipe:
            out[name] += sorted(n for n in archives.files if n.startswith("sound\\fx\\" + recipe["creak"][0]))
    squeaks = []
    for path in SQUEAK_SCUFFS + [SQUEAK_THUD, SQUEAK_SOURCE]:
        found = sorted(n for n in archives.files if n.startswith("sound\\fx\\" + path))
        if not found:
            raise SystemExit(f"the squeak slide: nothing matches {path}")
        squeaks += found[:1]
    out["SlideSmooth"] = out["SprintSlideSmooth"] = squeaks
    out["ClothMove"] = out["ClothUp"] + [f for f in out["ClothDown"] if f not in out["ClothUp"]]
    out["GearMove"] = out["GearMetal"]
    # Of the glass component sounds only 06 to 14 suit; the picker can't flag part of a sound.
    out["GlassDebris"] = [f for f in out["GlassDebris"] if "components_glass_" not in f] + GLASS
    leaves = out.pop("LeavesAbove")
    for name in LEAF_TAKES:
        out[name] = leaves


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


def soften(clip):
    """Fade in and out, so that a step's sound has no hard start or end."""
    rise = min(int(RATE * 0.09), len(clip) // 4)
    fall = len(clip) // 2
    out = clip.copy()
    out[:rise] *= np.sin(np.linspace(0, np.pi / 2, rise)) ** 2
    out[-fall:] *= np.cos(np.linspace(0, np.pi / 2, fall)) ** 2
    return out


def lay(out, position, grain):
    """Add a piece to a loop, wrapping at its end."""
    np.add.at(out, (position + np.arange(len(grain))) % len(out), grain)


def finish(out, level):
    out = out * (10 ** (level / 20) / np.sqrt(np.mean(out ** 2)))
    return PEAK * np.tanh(out / PEAK)  # soft limit


def rustle_loop(clips, level, cutoff, seconds, seed):
    """A seamless rustle: long, overlapping stretches of the clips laid around a circle."""
    random = np.random.default_rng(seed)
    sources = []
    for clip in clips:
        clip = high_pass(clip, cutoff)
        loud = envelope(clip, 0.02)
        sources.append((clip / np.sqrt(np.mean(clip ** 2)), np.nonzero(loud > 0.2 * loud.max())[0]))
    out = np.zeros(RATE * seconds)
    size = int(RATE * RUSTLE_PIECE)
    window = np.hanning(size)
    for position in range(0, len(out), size // RUSTLE_OVERLAP):
        clip, sounding = sources[random.integers(len(sources))]
        speed = random.uniform(0.9, 1.1)
        start = max(random.choice(sounding) - size // 3, 0)
        grain = resample(clip[start:start + int(size * speed) + 2], speed)[:size]
        grain = np.pad(grain, (0, size - len(grain)))
        lay(out, position + random.integers(size // RUSTLE_OVERLAP), grain * window)
    return finish(out, level)


def cloth_loop(clips, level, cutoff, seconds, seed, style):
    """A cloth movement loop from what follows each clip's attack, so that no piece has a start of
    its own, and few pieces at once, as many of them merge into the sound of running water."""
    speed, overlap = CLOTH_STYLES[style]
    random = np.random.default_rng(seed)
    tails = []
    for clip in clips:
        clip = high_pass(clip, cutoff)
        loud = envelope(clip, 0.03)
        first = np.argmax(loud) + RATE // 50
        span = slice(first, np.nonzero(loud > 0.1 * loud.max())[0][-1] + 1)
        tail = clip[span] / (loud[span] + 0.05 * loud.max()) ** 0.8  # hold up the decay
        if len(tail) > RATE // 10:
            tails.append(resample(tail / np.sqrt(np.mean(tail ** 2)), speed))
    out = np.zeros(RATE * seconds)
    size = int(RATE * 0.5)
    count = int(np.ceil(len(out) * overlap / np.mean([min(len(t), size) for t in tails])))
    queue = []
    for i in range(count):
        if not queue:
            queue = list(random.permutation(len(tails)))  # no clip over itself, which phases
        tail = tails[queue.pop()]
        length = min(size, len(tail))
        start = random.integers(len(tail) - length + 1)
        position = i * len(out) // count + random.integers(len(out) // count)
        lay(out, position, tail[start:start + length] * np.hanning(length))
    return finish(out, level)


def limit(samples, boost, ceiling=10 ** (-0.5 / 20)):
    """Louder by `boost` dB, with the gain eased down around any peak that would pass the ceiling."""
    out = samples * 10 ** (boost / 20)
    size = int(RATE * 0.004)
    peaks = np.lib.stride_tricks.sliding_window_view(np.pad(np.abs(out), size), 2 * size + 1).max(axis=1)
    gain = np.minimum(1.0, ceiling / np.maximum(peaks, 1e-9))
    gain = np.convolve(np.pad(gain, size // 2, "edge"), np.ones(size) / size, "same")[size // 2:-(size // 2)]
    return out * gain


def reverb(dry, random):
    """The sound in an open wood: no walls, so nothing early or dense, only a few faint returns from
    trunks further off, spread out in time."""
    impulse = np.zeros(int(RATE * REVERB_SECONDS))
    burst = int(RATE * 0.008)
    # One return in each stretch, so they neither bunch up nor keep a beat.
    edges = np.linspace(REVERB_FIRST, REVERB_SECONDS - 0.01, REVERB_RETURNS + 1)
    for start, end in zip(edges[:-1], edges[1:]):
        at = random.uniform(start, end)
        first = int(at * RATE)
        piece = random.standard_normal(burst) * np.linspace(1, 0, burst) * random.uniform(0.5, 1.0)
        piece = piece[:len(impulse) - first]
        impulse[first:first + len(piece)] += piece * (REVERB_FIRST / at)  # weaker with distance
    # Foliage and air take the top off the returns.
    spectrum = np.fft.rfft(impulse)
    frequency = np.fft.rfftfreq(len(impulse), 1 / RATE)
    impulse = high_pass(np.fft.irfft(spectrum / (1 + (frequency / 3000) ** 2), len(impulse)), 500)
    size = len(dry) + len(impulse)
    wet = np.fft.irfft(np.fft.rfft(dry, size) * np.fft.rfft(impulse, size), size)
    wet *= 10 ** (REVERB_MIX / 20) * np.linalg.norm(dry) / np.linalg.norm(wet)
    wet[:len(dry)] += dry
    fade = int(RATE * 0.4)
    wet[-fade:] *= np.cos(np.linspace(0, np.pi / 2, fade)) ** 2
    return wet


def creaks(clip):
    """The liveliest short stretches of a long creak."""
    clip = high_pass(resample(clip, CREAK_SPEED), 200)
    size, step = int(RATE * CREAK_SECONDS), RATE // 100
    energy = np.array([np.sum(clip[i:i + size] ** 2) for i in range(0, max(len(clip) - size, 1), step)])
    best, pieces = energy.max(), []
    while len(pieces) < CREAK_PIECES and energy.max() > 0.25 * best:
        at = int(energy.argmax())
        piece = clip[at * step:at * step + size].copy()
        rise, fall = min(RATE // 25, len(piece) // 4), len(piece) // 2
        piece[:rise] *= np.sin(np.linspace(0, np.pi / 2, rise)) ** 2
        piece[-fall:] *= np.cos(np.linspace(0, np.pi / 2, fall)) ** 2
        pieces.append(piece * (PEAK / np.abs(piece).max()))
        energy[max(at - size // step, 0):at + size // step] = 0  # no overlap with this one
    return pieces


def slide(layers, recipe, seed, creak=None):
    """A scrape over a surface: a continuous stretch of each layer, then given a slide's tone and
    swell. layers is (clip, level) pairs."""
    random = np.random.default_rng(seed)
    size = int(RATE * recipe["seconds"])
    out = np.zeros(size)
    for index, (clip, level) in enumerate(layers):
        clip = trim_start(clip)
        if index == 0 and "window" in recipe:
            clip = clip[slice(*(int(RATE * at) for at in recipe["window"]))]
        clip = resample(clip, random.uniform(0.8, 1.0))
        fade = min(RATE // 10, len(clip) // 3)
        rise = np.sin(np.linspace(0, np.pi / 2, fade))
        once = clip
        while len(clip) < size:  # a short source goes round again, crossfaded
            clip = np.concatenate((clip[:-fade], clip[-fade:] * rise[::-1] + once[:fade] * rise, once[fade:]))
        if len(clip) > size:  # a long source: any stretch with something going on
            starts = np.arange(0, len(clip) - size, RATE // 10)
            energy = np.array([np.sum(clip[s:s + size] ** 2) for s in starts])
            start = int(random.choice(starts[energy >= np.median(energy)]))
        else:
            start = 0
        piece = clip[start:start + size]
        out[:len(piece)] += level * piece / max(np.sqrt(np.mean(piece ** 2)), 1e-9)

    # Tone: bring each band to its share.
    spectrum = np.fft.rfft(out)
    frequency = np.fft.rfftfreq(size, 1 / RATE)
    total = np.sum(np.abs(spectrum) ** 2)
    centres, gains = [], []
    for low, high, share in zip(SLIDE_BANDS[:-1], SLIDE_BANDS[1:], recipe["bands"]):
        now = np.sum(np.abs(spectrum[(frequency >= low) & (frequency < high)]) ** 2) / total
        centres.append(np.log2(np.sqrt(max(low, 60) * high)))
        gains.append(np.clip(np.sqrt(share / 100 / max(now, 1e-9)), 0.1, 6.0))
    out = np.fft.irfft(spectrum * np.interp(np.log2(np.maximum(frequency, 30)), centres, gains), size)
    spectrum = np.fft.rfft(high_pass(out, 60))
    shelf = recipe.get("shelf", SLIDE_SHELF) / (1 + (3500 / np.maximum(frequency, 1)) ** 3)
    spectrum *= 10 ** (shelf / 20) / np.sqrt(1 + (frequency / SLIDE_TOP) ** 12)
    out = np.fft.irfft(spectrum, size)

    # Swell: take out most of the sources' own rise and fall, keeping their grit, and follow the shape.
    out /= np.maximum(envelope(out, 0.08), 1e-9) ** recipe.get("flatten", 0.7)
    out *= np.interp(np.linspace(0, 1, size), np.linspace(0, 1, len(recipe["shape"])), recipe["shape"])
    # Grit: many tiny random ticks, too close together to count as steps.
    ticks = np.zeros(size)
    ticks[random.integers(0, size, int(recipe["seconds"] * 45))] = random.uniform(0.2, 1.0, int(recipe["seconds"] * 45))
    decay = np.exp(-np.arange(int(RATE * 0.012)) / (RATE * 0.003))
    out *= 1 + recipe["grit"] * np.convolve(ticks, decay)[:size]
    rise, fall = int(RATE * 0.012), int(RATE * 0.08)
    if creak is not None:  # added after the shaping, which would bring it up to the slide's level
        start = int(RATE * min(0.1, 0.2 * recipe["seconds"]))  # after the first hit, which would hide it
        piece = creak[:size - start] * np.sqrt(np.mean(out ** 2) / np.mean(creak[:size - start] ** 2))
        out[start:start + len(piece)] += recipe["creak"][1] * piece
        out[-fall:] *= np.linspace(1, 0, fall)
    out[:rise] *= np.linspace(0, 1, rise) ** 2
    out[-fall:] *= np.cos(np.linspace(0, np.pi / 2, fall)) ** 2
    return limit(out * 10 ** (SLIDE_LEVEL / 20) / np.sqrt(np.mean(out ** 2)), 0)


def shift(samples, ratio):
    """Higher by `ratio` in pitch and no shorter."""
    raw = subprocess.run(["ffmpeg", "-v", "error", "-f", "f64le", "-ar", str(RATE), "-ac", "1", "-i", "-",
                          "-af", f"rubberband=pitch={ratio}", "-f", "f64le", "-"],
                         input=samples.tobytes(), check=True, capture_output=True).stdout
    return np.frombuffer(raw, np.float64).copy()


def wipe_squeaks(clip, pitch=SQUEAK_PITCH):
    pieces = []
    for at, seconds, was in WIPE_SQUEAKS:
        piece = shift(clip[int(at * RATE):int((at + seconds) * RATE)], pitch / was)
        spectrum = np.fft.rfft(piece)
        frequency = np.fft.rfftfreq(len(piece), 1 / RATE)
        keep = 1.0 * ((frequency > 0.75 * pitch) & (frequency < 1.4 * pitch))  # the squeak
        keep += 0.9 * ((frequency > 1.6 * pitch) & (frequency < 3.5 * pitch))  # and its overtones
        piece = np.fft.irfft(spectrum * keep, len(piece))
        rise, fall = min(RATE // 100, len(piece) // 4), len(piece) // 3
        piece[:rise] *= np.linspace(0, 1, rise)
        piece[-fall:] *= np.cos(np.linspace(0, np.pi / 2, fall)) ** 2
        pieces.append(piece / np.abs(piece).max())
    return pieces


def room(dry, random):
    """A hard-walled room around it: dense early returns that are gone within half a second."""
    time = np.arange(int(RATE * 0.4)) / RATE
    impulse = random.standard_normal(len(time)) * np.exp(-time / 0.065)
    impulse[time < 0.008] = 0
    for at, level in ((0.011, 6.0), (0.017, 4.5), (0.029, 3.5)):
        impulse[int(at * RATE)] += level
    frequency = np.fft.rfftfreq(len(impulse), 1 / RATE)
    impulse = np.fft.irfft(np.fft.rfft(impulse) / np.sqrt(1 + (frequency / 7000) ** 2), len(impulse))
    size = len(dry) + len(impulse)
    wet = np.fft.irfft(np.fft.rfft(dry, size) * np.fft.rfft(impulse, size), size)
    wet *= 10 ** (ROOM_MIX / 20) * np.linalg.norm(dry) / np.linalg.norm(wet)
    wet[:len(dry)] += dry
    fade = int(RATE * 0.15)
    wet[-fade:] *= np.cos(np.linspace(0, np.pi / 2, fade)) ** 2
    return wet


def squeak_slide(scuffs, thud, chirps, seconds, seed):
    """A sole catching on a polished floor: the scuff dies away fast, with one chirp early in it and,
    in a longer slide, more of them as it goes."""
    random = np.random.default_rng(seed)
    size = int(RATE * seconds)
    scuff = high_pass(trim_start(scuffs[seed % len(scuffs)]), 150)[:size]
    scuff = np.pad(scuff, (0, size - len(scuff)))
    scuff = scuff / np.maximum(envelope(scuff, 0.05), 1e-9) ** 0.6
    scuff *= np.exp(-np.arange(size) / (RATE * 0.035))  # gone quickly, or it sounds like cloth
    spectrum = np.fft.rfft(scuff)
    frequency = np.fft.rfftfreq(size, 1 / RATE)
    scuff = np.fft.irfft(spectrum / np.sqrt(1 + (frequency / 11000) ** 4), size)
    spectrum = np.fft.rfft(scuff)  # its top lifted, as the sweep has little of it
    scuff = np.fft.irfft(spectrum * (1 + 0.6 / (1 + (5000 / np.maximum(frequency, 1)) ** 4)), size)
    # Eased in and kept under the squeak, or the start is heard as a burst of hiss.
    ease = int(RATE * 0.05)
    scuff[:ease] *= np.linspace(0.15, 1, ease) ** 2
    out = 0.55 * scuff / np.sqrt(np.mean(scuff ** 2))
    low = trim_start(thud)[:size]
    low = np.pad(low, (0, size - len(low)))
    low = np.fft.irfft(np.fft.rfft(low) / np.sqrt(1 + (frequency / 300) ** 6), size)
    low = high_pass(low, 80) * np.exp(-np.arange(size) / (RATE * 0.05))
    out += 0.8 * low / np.sqrt(np.mean(low ** 2))
    at, level = 0.03, 1.0
    for i in range(1 + int(seconds / 0.3)):
        piece = resample(chirps[(seed + i) % len(chirps)], random.uniform(0.93, 1.08))
        start = int(at * RATE)
        ring = np.exp(-np.arange(int(RATE * 0.12)) / (RATE * 0.025))
        tail = np.sin(2 * np.pi * np.argmax(np.abs(np.fft.rfft(piece))) * RATE / len(piece) * np.arange(len(ring)) / RATE)
        piece = np.concatenate((piece, 0.25 * ring * tail))[:size - start]  # the floor rings on a moment
        out[start:start + len(piece)] += 5.5 * level * piece
        at, level = at + random.uniform(0.14, 0.24), level * 0.6
    rise, fall = int(RATE * 0.006), int(RATE * 0.06)
    out[:rise] *= np.linspace(0, 1, rise)
    out[-fall:] *= np.cos(np.linspace(0, np.pi / 2, fall)) ** 2
    level = 10 ** (SLIDE_LEVEL / 20) / np.sqrt(np.mean(out ** 2))  # before the room's tail thins the average
    return limit(room(out, random) * level, 0)


def canopy(clips, seed):
    """A light stir overhead, as from someone brushing the tree: a few short, thin pieces of the
    clips, one after another, dying away."""
    random = np.random.default_rng(seed)
    out = np.zeros(int(RATE * CANOPY_SECONDS))
    order = random.permutation(len(clips))
    at = 0.0
    for i in range(CANOPY_PIECES):
        clip = clips[order[i % len(clips)]]
        piece = resample(trim_start(clip), random.uniform(1.0, 1.25))[:int(RATE * 0.6)]
        piece = soften(high_pass(piece, CANOPY_HIGH_PASS) / np.abs(clip).max())
        start = int(at * RATE)
        piece = piece[:len(out) - start]
        out[start:start + len(piece)] += piece * np.exp(-at / 0.7) * random.uniform(0.7, 1.0)
        at += random.uniform(0.15, 0.3)
    fade = int(RATE * 0.5)
    out[-fade:] *= np.cos(np.linspace(0, np.pi / 2, fade)) ** 2
    out = reverb(out, random)
    return limit(out * 10 ** (CANOPY_LEVEL / 20) / np.sqrt(np.mean(out[:RATE] ** 2)), 0)


def loop(name, clips, seed, style=CLOTH_STYLE, seconds=None):
    level, cutoff, length, _ = LOOPS[name]
    if name == "ClothMove":
        return cloth_loop(clips, level, cutoff, seconds or length, seed, style)
    return rustle_loop(clips, level, cutoff, seconds or length, seed)


def audition(out, archives, folder):
    """One sample per cloth style, to choose between by ear."""
    folder.mkdir(parents=True, exist_ok=True)
    clips = [decode(archives.read(find_file(archives, f, "sound"))) for f in out["ClothMove"]]
    for style in CLOTH_STYLES:
        write_wav(folder / f"cloth_{style}.wav", loop("ClothMove", clips, 0, style, seconds=9))
    print(f"wrote {folder}")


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
        clips = [decode(archives.read(find_file(archives, f, "sound"))) for f in out[name]]
        clips = [c for c in clips if len(c) and np.abs(c).max() > 0]
        if not clips:
            made[name] = []
        elif name in LEAF_TAKES:
            made[name] = [canopy(clips, LEAF_TAKES.index(name))]
        elif name == "WoodCreak":
            made[name] = [piece for c in clips for piece in creaks(c)]
        elif name.endswith("SlideSmooth"):
            count = len(SQUEAK_SCUFFS) + 1  # and the thud
            chirps = wipe_squeaks(clips[count])
            seconds = SPRINT_SLIDE_SECONDS if name.startswith("Sprint") else SLIDE_SECONDS
            made[name] = [squeak_slide(clips[:count - 1], clips[count - 1], chirps, seconds, seed) for seed in range(SLIDE_VARIANTS)]
        elif name in SLIDES:
            layers = list(zip(clips, (level for _, level in SLIDES[name]["layers"])))
            pieces = [p for c in clips[len(layers):] for p in creaks(c)]
            made[name] = [slide(layers, SLIDES[name], seed, pieces[seed * 5 % len(pieces)] if pieces else None)
                          for seed in range(SLIDE_VARIANTS)]
        elif name in LOOPS:
            made[name] = [loop(name, clips, seed) for seed in range(LOOPS[name][3])]
        else:
            shape = soften if name == "GearMove" else (lambda c: c)
            made[name] = [shape(trim_start(c)) * (PEAK / np.abs(c).max()) for c in clips]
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
                if kind == b"ONAM" and name in LEAF_TAKES and offset == NPC_OFFSET:
                    value = struct.pack("<I", FAR_OUTPUT)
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


# Mesh flags for debris, in the order the plugin reads the columns.
UNDERFOOT = ("pebbles", "wood", "metal", "glass", "trash", "meat")


def mesh_list(picks):
    lines = ["# model\tdensity\ttrunk\toverhead\tsnap\tshape\tradius\ttrunkRadius\theight\tboxX\tboxY\tlength\twidth\tangle\tpebbles\twood\tmetal\tglass\ttrash\tmeat"]
    for model, pick in sorted(picks["meshes"].items()):
        density = pick.get("density", "none")
        if density == "none" and not (pick.get("trunk") or pick.get("overhead") or pick.get("snap")
                                  or any(pick.get(k) for k in UNDERFOOT)):
            continue
        values = [model, density, *(int(bool(pick.get(k))) for k in ("trunk", "overhead", "snap")),
                  pick.get("shape", "cylinder"),
                  *(pick.get(k, 0) for k in ("radius", "trunkRadius", "height", "boxX", "boxY", "length", "width", "angle")),
                  *(int(bool(pick.get(k))) for k in UNDERFOOT)]
        lines.append("\t".join(str(v) for v in values))
    return "\n".join(lines) + "\n"


def smooth_cells():
    """The cells judged smooth on the picker's Cells page, as the plugin reads them."""
    path = REPO / "data" / "smooth_cells.json"
    cells = json.loads(path.read_text("utf-8")) if path.exists() else {}
    lines = ["# Cells whose floors squeak; chosen on the picker's Cells page."]
    for key, cell in sorted(cells.items()):
        if cell["smooth"]:
            plugin_name, form = key.split("|")
            lines.append(f"{plugin_name}\t{form}\t{cell['name'] or cell['edid']}")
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
    (plugins / "QuitRattling_smooth.txt").write_text(smooth_cells(), "utf-8", newline="\n")
    if not (plugins / "QuitRattling.ini").exists():  # keep the user's edits
        shutil.copy(REPO / "data" / "QuitRattling.ini", plugins / "QuitRattling.ini")
    print(f"wrote {target}")


if __name__ == "__main__":
    main()
