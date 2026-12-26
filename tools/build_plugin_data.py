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
# Others' FAR_NPC sounds get their own output model, a copy of the footsteps' with these distances.
NEAR_TEMPLATE, NEAR_DISTANCES, NEAR_ID = "SOMMono01500", (300, 2000), 0x880
MATCHED = ("WoodCreak", "MetalPop")  # levelled to the stick snaps
# Their files' lengths, seconds: a few short, a single creak or pop, and the rest spread over a range.
SHORT_LENGTH, SHORT_COUNT, LONG_LENGTHS = 0.4, 3, (0.45, 0.7)
FAR_NPC = ("RustleLight", "RustleHeavy", "StickSnap", "WoodCreak", "MetalPop")  # what gives an NPC or animal away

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
GLASS = [f"sound\\fx\\ui\\mods\\components\\glass\\ui_mods_components_glass_{i:02}.xwm" for i in range(6, 13)]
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
CANOPY_LEVEL = -28  # dB RMS over the first second
# Metal floor pops, each chosen by ear from a longer recording: (files starting with, which of them,
# playback speed, how the moment is found, seconds or how many stronger moments to pass over).
_AMB = "amb\\exteriors\\"
_WRECK = _AMB + "shipmetal\\amb_ext_shipwreck_spot_creak"
_SHIP = _AMB + "shipmetal\\amb_ext_ship_metal_creak"
_INDUSTRIAL = "amb\\interiors\\industrialsaugus\\amb_int_industrial_saugus_region_creak"
_PRYDWEN = _AMB + "prydwen\\amb_ext_prydwen_creaking_3d"
METAL_POPS = [
    (_WRECK, 0, 1.0, "sudden", 0.45), (_SHIP, 0, 1.2, "sudden", 0.45), (_INDUSTRIAL, 2, 1.2, "sudden", 0.45),
    (_PRYDWEN, 1, 1.3, "sudden", 0.45), ("phy\\metalbarreltrashcan\\phy_metal_barreltrashcan", 5, 0.9, "attack", 0.35),
    (_WRECK, 1, 1.0, "nth", 0), (_WRECK, 2, 1.0, "nth", 0), (_WRECK, 3, 1.0, "nth", 0),
    (_SHIP, 1, 1.2, "nth", 0), (_SHIP, 2, 1.2, "nth", 0), (_INDUSTRIAL, 0, 1.2, "nth", 0),
    (_INDUSTRIAL, 5, 1.2, "nth", 0), (_PRYDWEN, 3, 1.3, "nth", 0), (_PRYDWEN, 6, 1.3, "nth", 0),
]
# Glass underfoot, chosen by ear: (crunch, delay, level, second crunch), a crunch being (which of
# GLASS, seconds, how many stronger stretches to pass over). Steps for walking and running, then what
# sounds more like something falling into glass, for sprinting.
def _one(i, seconds):
    return ((i, seconds), 0, 0, None)


def _two(first, second, delay, level):
    return (first, delay, level, second)


# Walking over loose pieces: each step is the tails of two or three hit groups, chained. A hit is
# (seconds, level, which of GLASS, sample of the break in it, speed); the spacing was measured from
# another game's steps on ceramic shards.
GLASS_HITS = [
    [(0, 0.86425, 5, 8624, 1.2045), (0.05, 0.87662, 6, 7128, 1.32915), (0.135, 0.53975, 5, 16016, 1.25381), (0.205, 0.56804, 4, 12848, 1.23729), (0.3, 0.50244, 4, 12848, 1.26367)],
    [(0, 1, 6, 0, 1.22536), (0.07, 0.79199, 3, 13464, 1.28507), (0.19, 0.40355, 4, 6336, 1.3209)],
    [(0, 1, 3, 5544, 1.33568), (0.065, 0.85141, 3, 7656, 1.15455), (0.15, 0.73424, 6, 3784, 1.28552)],
    [(0, 1, 5, 5984, 1.36284), (0.07, 0.79199, 0, 12320, 1.15321), (0.19, 0.40355, 1, 13200, 1.35708)],
    [(0, 1, 5, 16016, 1.30618), (0.045, 0.6618, 6, 3784, 1.3411), (0.09, 0.55122, 3, 13464, 1.38515), (0.245, 0.54473, 1, 2112, 1.30868)],
    [(0, 1, 3, 5544, 1.27442), (0.045, 0.79134, 5, 13200, 1.20834), (0.115, 0.57682, 6, 12584, 1.27447), (0.2, 0.50712, 4, 4136, 1.33634)],
    [(0, 0.78789, 5, 19800, 1.32032), (0.07, 1, 5, 8624, 1.18133), (0.115, 0.72987, 4, 176, 1.26847), (0.18, 0.52649, 5, 19800, 1.35671)],
    [(0, 1, 6, 0, 1.34517), (0.045, 0.79134, 5, 3784, 1.24582), (0.115, 0.57682, 5, 19800, 1.26383), (0.2, 0.50712, 0, 12320, 1.23282)],
    [(0, 1, 4, 6336, 1.39811), (0.045, 0.79134, 1, 9504, 1.22726), (0.115, 0.57682, 1, 7128, 1.19159), (0.2, 0.50712, 5, 16016, 1.29842)],
    [(0, 1, 6, 12584, 1.21059), (0.07, 0.79199, 4, 176, 1.24816), (0.19, 0.40355, 4, 6336, 1.29459)],
    [(0, 1, 1, 13200, 1.27954), (0.07, 0.79199, 0, 8712, 1.27593), (0.19, 0.40355, 1, 19360, 1.17816)],
    [(0, 1, 4, 6336, 1.32961), (0.065, 0.74224, 0, 12320, 1.2667), (0.155, 0.57492, 1, 19360, 1.39172)],
]
# (which hit group, seconds into the step)
GLASS_STEPS = [
    [(1, 0), (8, 0.142051)],
    [(0, 0), (2, 0.127325)],
    [(2, 0), (1, 0.114547)],
    [(8, 0), (10, 0.127225)],
    [(1, 0), (8, 0.121368)],
    [(10, 0), (7, 0.121709)],
    [(10, 0), (11, 0.145668), (0, 0.279075)],
    [(9, 0), (3, 0.138279), (2, 0.263248)],
    [(6, 0), (7, 0.135204), (11, 0.25713)],
    [(8, 0), (2, 0.143195), (3, 0.279502)],
    [(2, 0), (10, 0.145139), (9, 0.259232)],
    [(10, 0), (7, 0.115853), (4, 0.25379)],
]
GLASS_TAIL = 0.55  # share of a group's sound dropped from its front, where it is dense
GLASS_PITCH = 1.25  # smaller pieces
GLASS_SPRINTS = [_one(3, 0.5), _one(4, 0.45), _one(5, 0.45), _two((4, 0.45), (0, 0.45, 1), 0.11, 0.8)]
# Wet gear. The drip is one baked sound: single drops, from a pour thinning to the last few.
DRIP_SOURCES = ["amb\\water\\interior\\drip\\amb_water_drip_a", "amb\\water\\interior\\drip\\amb_int_spot_water_drip_ground_a_0"]
POUR_SOURCE = "amb\\waterfall\\amb_waterfallsplatter_small"
SQUELCH_SOURCE = "fst\\player\\water\\fst_player_water_walk"
DRIP_SECONDS = 20.0
# Where in the drip each depth of water starts. Must match kOffsets in src/Wet.cpp.
DRIP_STARTS = {"Drip": 0.0, "DripWaist": 5.0, "DripShallow": 12.0}
# Both are this much louder than approved, so that the menu's default of 0.7 plays them as approved.
WET_HEADROOM = 1 / 0.7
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
          "SprintSlideConcrete", "SprintSlideWood", "SprintSlideMetal", "SprintSlideDirt", "SprintSlideGravel",
          "WoodDebris", "MetalDebris", "GlassDebris", "Trash", "Meat", "WoodCreak", "MetalPop", "GlassSprint",
          "Drip", "DripWaist", "DripShallow", "Squelch"]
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
    out["ClothMove"] = out["ClothUp"] + [f for f in out["ClothDown"] if f not in out["ClothUp"]]
    out["GearMove"] = out["GearMetal"]
    under = lambda prefix: sorted(n for n in archives.files if n.startswith("sound\\fx\\" + prefix))
    for name in DRIP_STARTS:
        out[name] = [f for prefix in DRIP_SOURCES + [POUR_SOURCE] for f in under(prefix)]
    out["Squelch"] = under(SQUELCH_SOURCE)
    out["MetalPop"] = [under(prefix)[index] for prefix, index, *_ in METAL_POPS]
    # Of the glass component sounds only 06 to 12 suit; the picker can't flag part of a sound.
    # Both glass sets are cut from those alone (see GLASS_STEPS).
    out["GlassDebris"] = out["GlassSprint"] = GLASS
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


def creaks(clip, lengths=None):
    """The liveliest short stretches of a long creak. With lengths, an iterator of seconds, each
    stretch starts where the short one would and lasts that long."""
    clip = high_pass(resample(clip, CREAK_SPEED), 200)
    size, step = int(RATE * CREAK_SECONDS), RATE // 100
    energy = np.array([np.sum(clip[i:i + size] ** 2) for i in range(0, max(len(clip) - size, 1), step)])
    best, pieces = energy.max(), []
    while len(pieces) < CREAK_PIECES and energy.max() > 0.25 * best:
        at = int(energy.argmax())
        wanted = size if lengths is None else int(next(lengths) * RATE)
        start = max(min(at * step, len(clip) - wanted), 0)  # earlier, if the recording runs out
        piece = clip[start:start + wanted].copy()
        rise = min(RATE // 25, len(piece) // 4)
        piece[:rise] *= np.sin(np.linspace(0, np.pi / 2, rise)) ** 2
        if lengths is None:
            fall = len(piece) // 2
            piece[-fall:] *= np.cos(np.linspace(0, np.pi / 2, fall)) ** 2
        else:
            piece = release(piece)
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


def band(x, low=0, high=20000):
    size = len(x) + 4096
    frequency = np.fft.rfftfreq(size, 1 / RATE)
    gain = 1 / (1 + (frequency / high) ** 4)
    if low:
        gain *= (frequency / low) ** 4 / (1 + (frequency / low) ** 4)
    return np.fft.irfft(np.fft.rfft(x, size) * gain, size)[:len(x)]


def unit(x):
    return x / max(np.abs(x).max(), 1e-9)


def drip_drops(clips):
    """The single drops in longer recordings of dripping."""
    pool = []
    step = int(RATE * 0.005)
    for x in clips:
        e = np.array([np.sqrt(np.mean(x[i:i + step] ** 2)) for i in range(0, len(x) - step, step)])
        onsets, last = [], -99
        for i in range(2, len(e)):
            if e[i] > e.max() * 0.12 and e[i] > 2 * e[i - 2] and i - last > 12:
                onsets.append(i)
                last = i
        for a, b in zip(onsets, onsets[1:] + [len(e)]):
            drop = x[max(a * step - step, 0):min(b * step - step, a * step + int(0.22 * RATE))].copy()
            if len(drop) < int(0.03 * RATE):
                continue
            rise, fall = int(0.002 * RATE), len(drop) // 2
            drop[:rise] *= np.linspace(0, 1, rise)
            drop[-fall:] *= np.linspace(1, 0, fall) ** 2
            pool.append(unit(band(unit(band(drop, 200)), 200, 6500)))
    return pool


def drip(drops, pour):
    """Water running off someone just out of it: a pour, then fewer and fewer drops."""
    random = np.random.default_rng(5)
    out = np.zeros(int((DRIP_SECONDS + 1) * RATE))

    def add(x, at, gain):
        first = int(at * RATE)
        x = x[:max(len(out) - first, 0)]
        out[first:first + len(x)] += gain * x

    t = 0.0
    while t < DRIP_SECONDS:
        k = t / DRIP_SECONDS
        rate = 55 * (0.5 / 55) ** (k ** 0.7)  # drops a second
        drop = drops[random.integers(len(drops))]
        add(drop, t, random.uniform(0.4, 1) * (0.55 - 0.25 * k))
        t += random.exponential(1 / rate) * 0.8 + 0.2 / rate
    size = int(6 * RATE)
    stream = band(pour[:size], 400, 6500)
    swell = np.exp(-np.arange(size) / RATE / 1.6)
    swell[-RATE:] *= np.linspace(1, 0, RATE)
    rise = int(0.15 * RATE)
    swell[:rise] *= np.linspace(0, 1, rise)
    add(unit(stream) * swell, 0, 0.35)
    return unit(out * 0.35) * 0.55


def squelch(clip):
    clip = band(clip, 120, 3200)
    first = np.argmax(np.abs(clip) > 0.1 * np.abs(clip).max())
    out = clip[max(first - 200, 0):][:int(0.28 * RATE)].copy()
    fall = len(out) // 2
    out[-fall:] *= np.linspace(1, 0, fall) ** 2
    return unit(out) * 0.3 * WET_HEADROOM


def cut_hit(x, seconds, at=None):
    """A knock from `at`, or from the first strong moment, dying away."""
    if at is None:
        step = RATE // 200
        e = np.array([np.abs(x[i:i + step]).max() for i in range(0, len(x) - step, step)])
        at = int(np.argmax(e > 0.5 * e.max())) * step
    out = band(x[max(at - RATE // 200, 0):at + int(seconds * RATE)], 60, 16000)
    rise = RATE // 500
    out[:rise] *= np.linspace(0, 1, rise)
    return unit(release(out))


def metal_pop(clip, speed, how, argument, seconds):
    step = RATE // 100
    pitched = resample(clip, speed) if speed != 1 else clip
    if how == "attack":
        out = cut_hit(pitched, seconds)
    else:
        # "sudden" finds the moment before the change of speed, as it was chosen that way.
        x = clip if how == "sudden" else pitched
        e = np.array([np.sqrt(np.mean(x[i:i + step] ** 2)) for i in range(0, len(x) - step, step)])
        base = np.array([np.median(e[max(i - 30, 0):i + 1]) for i in range(len(e))])
        score = e / (base + 0.02 * e.max())
        if how == "sudden":
            found = int(np.argmax(score[:max(len(e) - int(argument * 100), 1)]))
            out = cut_hit(pitched, seconds, at=found * step)
        else:
            score = (score * (e > 0.12 * e.max()))[:max(len(e) - 45, 1)]
            for _ in range(argument + 1):
                found = int(np.argmax(score))
                score[max(found - 60, 0):found + 60] = 0
            out = cut_hit(pitched, seconds, at=found * step)
    # Level by the start of the knock, without letting a sharp one pass the others' peak.
    return out * min(0.5, 0.09 / np.sqrt(np.mean(out[:RATE // 8] ** 2))) * (PEAK / 0.5)


def loudness(x):
    """Roughly how loud a short sound seems: its loudest tenth of a second, with the weighting of the
    loudness standard (lows cut, highs lifted)."""
    spectrum = np.fft.rfft(x, len(x) + RATE // 10)
    frequency = np.fft.rfftfreq(len(x) + RATE // 10, 1 / RATE)
    low = (frequency / 100) ** 2 / (1 + (frequency / 100) ** 2)
    high = 1 + 0.58 / (1 + (1500 / np.maximum(frequency, 1)) ** 2)
    power = np.fft.irfft(spectrum * low * high) ** 2
    window = RATE // 10
    total = np.concatenate(([0], np.cumsum(power)))
    return np.sqrt((total[window:] - total[:-window]).max() / window)


def match(samples, target):
    """As loud as `target`, holding any peak that would clip."""
    for _ in range(3):  # limiting takes a little loudness back
        samples = limit(samples, 20 * np.log10(target / loudness(samples)))
    return samples


def piece_lengths(count, seed):
    """A length for each file, in no order that follows the files'."""
    lengths = [SHORT_LENGTH] * SHORT_COUNT + list(np.linspace(*LONG_LENGTHS, count - SHORT_COUNT))
    return [float(s) for s in np.random.default_rng(seed).permutation(lengths)]


def release(piece):
    """Die away over the last part only, so that the length is heard."""
    fall = len(piece) * 7 // 20
    piece[-fall:] *= np.cos(np.linspace(0, np.pi / 2, fall)) ** 2
    return piece


def crunch(clip, seconds, skip=0):
    """The stretch of a glass sound with the most breaking in it: many sharp rises, starting on one."""
    step = RATE // 200
    bright = high_pass(clip, 1500)
    e = np.array([np.sqrt(np.mean(bright[i:i + step] ** 2)) for i in range(0, len(clip) - step, step)])
    rises = np.maximum(np.diff(e, prepend=0), 0)
    count = int(seconds * 200)
    score = np.array([rises[i:i + count].sum() * (e[i] > 0.25 * e.max()) for i in range(max(len(e) - count // 2, 1))])
    for _ in range(skip):
        found = int(score.argmax())
        score[max(found - count // 2, 0):found + count // 2] = 0
    start = max(int(score.argmax()) * step - step, 0)
    out = clip[start:start + int(seconds * RATE)].copy()
    rise, fall = RATE // 500, len(out) * 2 // 5
    out[:rise] *= np.linspace(0, 1, rise)
    out[-fall:] *= np.cos(np.linspace(0, np.pi / 2, fall)) ** 2
    return unit(out)


def glass(clips, recipe):
    """One crunch, or two laid a moment apart, pressed together so that the small breaks come up."""
    first, delay, level, second = recipe
    out = crunch(clips[first[0]], *first[1:])
    if second:
        other = crunch(clips[second[0]], *second[1:])
        offset = int(delay * RATE)
        both = np.zeros(max(len(out), offset + len(other)))
        both[:len(out)] += out
        both[offset:offset + len(other)] += level * other
        out = unit(both)
    out = unit(np.tanh(1.8 * out))
    out = limit(out * min(0.7, 0.11 / np.sqrt(np.mean(out[:RATE // 5] ** 2))), 0)
    return out * (PEAK / 0.63)  # the loudest of them then peaks as other debris does


def glass_hits(clips, hits):
    """Separate hits laid out in time, brightened and pressed."""
    out = np.zeros(int(0.75 * RATE))
    for at, level, which, sample, speed in hits:
        piece = clips[which][max(sample - int(0.006 * RATE), 0):][:int(0.13 * RATE)].copy()
        rise = int(0.012 * RATE)
        piece[:rise] *= 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, rise))
        piece *= np.exp(-np.arange(len(piece)) / (0.045 * RATE))
        piece = resample(piece / np.abs(piece).max(), speed)
        start = int(min(at, 0.55) * RATE)
        piece = piece[:len(out) - start]
        out[start:start + len(piece)] += level * piece
    size = len(out) + RATE // 10
    frequency = np.fft.rfftfreq(size, 1 / RATE)
    gain = 10 ** (7 * np.clip(np.log2(np.maximum(frequency, 1) / 2500) / 1.3, 0, 1) / 20)
    gain *= (frequency / 600) ** 2 / (1 + (frequency / 600) ** 2)
    out = np.fft.irfft(np.fft.rfft(out, size) * gain)[:len(out)]
    out = np.tanh(2.2 * out / np.abs(out).max())
    live = np.nonzero(np.abs(out) > 0.015)[0]
    out = out[:min(live[-1] + RATE // 20, len(out))]
    fade = RATE // 40
    out[-fade:] *= np.linspace(1, 0, fade)
    return out * (0.45 / np.abs(out).max())


def glass_tail(sound, share):
    """What is left of a sound after `share` of its energy, from a quiet moment, dying away."""
    step = RATE // 200
    e = np.array([np.sqrt(np.mean(sound[i:i + step] ** 2)) for i in range(0, len(sound) - step, step)])
    past = int(np.searchsorted(np.cumsum(e ** 2) / np.sum(e ** 2), share))
    last = max(min(past + 16, len(e) - 40), past + 1)
    out = sound[(past + int(np.argmin(e[past:last]))) * step:].copy()
    rise = int(0.006 * RATE)
    out[:rise] *= np.linspace(0, 1, rise)
    out *= np.exp(-np.arange(len(out)) / (0.11 * RATE))
    live = np.nonzero(np.abs(out) > 0.008 * np.abs(out).max())[0]
    out = out[:live[-1] + 1]
    fall = int(0.03 * RATE)
    out[-fall:] *= np.linspace(1, 0, fall)
    return out * (0.35 / np.abs(out).max())


def pitched(sound, speed):
    """Faster and higher, resampled by ffmpeg."""
    raw = subprocess.run(["ffmpeg", "-v", "error", "-f", "f32le", "-ar", str(int(RATE * speed)), "-ac", "1", "-i", "-",
                          "-ar", str(RATE), "-f", "f32le", "-"], input=sound.astype(np.float32).tobytes(),
                         check=True, capture_output=True).stdout
    return np.frombuffer(raw, np.float32).astype(np.float64)


def glass_step(clips, parts):
    """Glass pieces underfoot: tails of hit groups, each quieter than the one before."""
    tails = [(int(at * RATE), level * pitched(glass_tail(glass_hits(clips, GLASS_HITS[n]), GLASS_TAIL), GLASS_PITCH))
             for (n, at), level in zip(parts, (1.0, 0.75, 0.55))]
    out = np.zeros(max(start + len(tail) for start, tail in tails))
    for start, tail in tails:
        out[start:start + len(tail)] += tail
    return out * (0.4 / np.abs(out).max())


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
        elif name in DRIP_STARTS:  # the last files are the pour's
            count = sum(f.startswith("sound\\fx\\" + POUR_SOURCE) for f in out[name])
            whole = drip(drip_drops(clips[:-count]), np.concatenate([unit(c) for c in clips[-count:]]))
            piece = whole[int(DRIP_STARTS[name] * RATE):] * WET_HEADROOM
            if DRIP_STARTS[name]:
                piece[:RATE // 20] *= np.linspace(0, 1, RATE // 20)
            made[name] = [piece]
        elif name in ("GlassDebris", "GlassSprint"):
            whole = [trim_start(c) * (PEAK / np.abs(c).max()) for c in clips]
            made[name] = ([glass_step(clips, parts) for parts in GLASS_STEPS] if name == "GlassDebris"
                          else [glass(whole, r) for r in GLASS_SPRINTS])
        elif name == "MetalPop":
            made[name] = [metal_pop(c, *recipe[2:], seconds)
                          for c, recipe, seconds in zip(clips, METAL_POPS, piece_lengths(len(METAL_POPS), 1))]
        elif name == "Squelch":
            made[name] = [squelch(c) for c in clips]
        elif name in LEAF_TAKES:
            made[name] = [canopy(clips, LEAF_TAKES.index(name))]
        elif name == "WoodCreak":
            count = sum(len(creaks(c)) for c in clips)
            lengths = iter(piece_lengths(count, 0))
            made[name] = [piece for c in clips for piece in creaks(c, lengths)]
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
        if name in MATCHED:  # these share a volume slider, so they must sound as loud as stick snaps do
            target = np.median([loudness(s) for s in snaps])
            made[name] = [match(s, target) for s in made[name]]
        if name == "StickSnap":
            snaps = made[name]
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
    for _, _, body in records(data_dir / "Fallout4.esm", {b"SOPM"}):
        fields = list(subrecords(body))
        if zstring(dict(fields)[b"EDID"]) == NEAR_TEMPLATE:
            output = [(k, v) for k, v in fields if k != b"EDID"]
    return found[PLAYER_TEMPLATE], found[NPC_TEMPLATE], output


def output_model(fields):
    body = subrecord(b"EDID", b"QR_NPCPlantsOutput\0")
    for kind, value in fields:
        if kind == b"ATTN":  # two floats in, the full-volume and silent distances
            value = value[:8] + struct.pack("<ff", *NEAR_DISTANCES) + value[16:]
        body += subrecord(kind, value)
    content = record(b"SOPM", 0x01000000 | NEAR_ID, body)
    return b"GRUP" + struct.pack("<I4sIII", 24 + len(content), b"SOPM", 0, 0, 0) + content


def plugin(made, templates):
    *templates, output = templates
    sounds = []
    for offset, suffix, template in zip((0, NPC_OFFSET), ("", "_NPC"), templates):
        for index, name in enumerate(SOUNDS):
            if not made[name]:
                continue  # the plugin treats a missing record as a silent role
            body = subrecord(b"EDID", f"QR_{name}{suffix}".encode() + b"\0")
            paths = b"".join(subrecord(b"ANAM", f"data\\Sound\\FX\\QuitRattling\\{f}".encode() + b"\0")
                             for f in made[name])
            for kind, value in template:
                if kind == b"ONAM" and offset == NPC_OFFSET and name in LEAF_TAKES:
                    value = struct.pack("<I", FAR_OUTPUT)
                elif kind == b"ONAM" and offset == NPC_OFFSET and name in FAR_NPC:
                    value = struct.pack("<I", 0x01000000 | NEAR_ID)
                body += subrecord(kind, value)
                if kind == b"GNAM":  # vanilla order: CNAM, GNAM, then the files
                    body += paths
            looping = name in LOOPS
            exact = looping or name in DRIP_STARTS  # a change of pitch would change how long it lasts
            body += subrecord(b"LNAM", bytes((0, 8 if looping else 0, 0, 0)))
            # Frequency shift and variance, priority, volume variance, attenuation.
            body += subrecord(b"BNAM", struct.pack("<bBBBH", 0, 0 if exact else 5, 128, 0 if exact else 2, 0))
            sounds.append(record(b"SNDR", 0x01000000 | (FIRST_ID + offset + index), body))
    content = b"".join(sounds)
    group = b"GRUP" + struct.pack("<I4sIII", 24 + len(content), b"SNDR", 0, 0, 0) + content
    header = (subrecord(b"HEDR", struct.pack("<fII", 0.95, len(sounds) + 3, FIRST_ID + 2 * NPC_OFFSET))
              + subrecord(b"CNAM", b"zzzynxbutbetter\0")
              + subrecord(b"MAST", b"Fallout4.esm\0") + subrecord(b"DATA", bytes(8)))
    return record(b"TES4", 0, header, flags=0x200) + output_model(output) + group  # 0x200: light plugin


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
