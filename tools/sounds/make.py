"""Cuts every sound of the game out of free recordings (all CC0) and writes assets/sounds/*.ogg and CREDITS.txt.

    pip install numpy soundfile
    python3 tools/sounds/make.py CACHE [--sheet DIR]      # downloads what it needs into CACHE (git, partial clones)

Nothing here is synthesised. A recipe says which recording a sound comes from and how it is cut, shifted and mixed.
--sheet draws spectrograms, to check cuts by eye."""
import re
import subprocess
import sys
from pathlib import Path

import numpy as np
import soundfile as sf

RATE = 32000
OUT = Path(__file__).resolve().parents[2] / "assets" / "sounds"
CACHE = Path(sys.argv[1])

LIB = "https://github.com/Robj1925/free-sfx-library.git"
REPOS = {"lib": LIB, "esc": "https://github.com/karolpiczak/ESC-50.git", "old": None}
L = "lib:sounds/lavender-cc0-sounds/"
IMPACT, RPG, BREAK, ITEMS = L + "kenney_impactsounds/Audio/", L + "kenney_rpgaudio/Audio/", L + "75-cc0-breaking-falling-hit-sfx/bfh1_", L + "80-CC0-RPG-SFX/"
MIX1, MIX2, MUD, WATER = L + "100-CC0-SFX/", L + "100-cc0-sfx-2/sfx100v2_", L + "25-CC0-mud-sfx/mud_", L + "40-cc0-water-splash-slime-sfx/"
BEAST1, BEAST2, FACE = L + "80-CC0-creature-SFX/", L + "80-CC0-creature-sfx-2/", L + "kenney_interfacesounds/Audio/"
ESC = "esc:audio/"
MUSIC = "https://github.com/zuujis-cc0/opengameart-music-%s.git"
used = set()


# --- reading ---------------------------------------------------------------------------------------------------------

def fetch(source):
    """'repo:path' -> local file; downloads single files from partial clones"""
    repo, path = source.split(":", 1)
    file = CACHE / "files" / repo / path
    if not file.exists():
        url = REPOS.get(repo) or MUSIC % repo[5:]
        clone = CACHE / repo
        if not clone.exists():
            subprocess.run(["git", "clone", "-q", "--filter=blob:none", "--no-checkout", "--depth", "1", url, clone], check=True)
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(subprocess.run(["git", "-C", clone, "show", "HEAD:" + path], check=True, capture_output=True).stdout)
    used.add(source)
    return file


def load(source, mono=True, rate=RATE):
    x, r = sf.read(fetch(source), dtype="float32", always_2d=True)
    x = x.mean(1, keepdims=True) if mono else x
    return resample(x, r / rate)[:, 0] if mono else resample(x, r / rate)


def resample(x, step):
    """step > 1 shortens and raises the pitch; filtered so that nothing folds back"""
    if abs(step - 1) < 1e-6:
        return x
    n = int(len(x) / step)
    size = 1 << int(np.ceil(np.log2(len(x) + 4096)))
    if step > 1:
        f = np.fft.rfft(x, size, axis=0)
        f[int(len(f) / step * 0.97):] = 0
        x = np.fft.irfft(f, size, axis=0)[:len(x)].astype("float32")
    at = np.arange(n) * step
    return np.stack([np.interp(at, np.arange(len(x)), c) for c in x.T], 1).astype("float32") if x.ndim > 1 else np.interp(at, np.arange(len(x)), x).astype("float32")


def level(x, ms=10):
    n = int(RATE * ms / 1000)
    k = max(1, len(x) // n)
    return np.sqrt((x[:k * n].reshape(k, n) ** 2).mean(1) + 1e-12)


def trim(x, drop=38):
    """cuts silence at both ends"""
    e = level(x, 5)
    on = np.nonzero(e > e.max() * 10 ** (-drop / 20))[0]
    n = int(RATE * 0.005)
    return x[max(0, on[0] - 1) * n:(on[-1] + 2) * n]


def events(x, drop=20, gap=0.12, least=0.05, most=9.0):
    """stretches that stand out of a longer recording -> (start, end, how clearly)"""
    e = level(x)
    ground = np.percentile(e, 20)
    on = e > max(e.max() * 10 ** (-drop / 20), ground * 1.6)
    out, start, quiet = [], None, 0
    for i, v in enumerate(list(on) + [False] * int(gap * 100 + 2)):
        if v:
            start, quiet = (i if start is None else start), 0
        elif start is not None:
            quiet += 1
            if quiet > gap * 100:
                a, b = start, i - quiet + 1
                if least <= (b - a) / 100 <= most:
                    part = e[a:b]
                    out.append((a / 100, b / 100, float(np.sqrt((part ** 2).mean()) / (ground + 1e-5) * part.max())))
                start = None
    return out


def cut(x, a, b, fade=0.02):
    x = x[int(max(0, a - 0.01) * RATE):int((b + 0.04) * RATE)].copy()
    n = min(len(x) // 2, int(fade * RATE))
    x[:n // 4] *= np.linspace(0, 1, n // 4)
    x[-n:] *= np.linspace(1, 0, n)
    return x


def best(sources, count, **how):
    """the clearest events of several recordings, at most two of each"""
    found = []
    for s in sources:
        x = load(s)
        mine = sorted(events(x, **how), key=lambda e: -e[2])[:2]
        found += [(e[2], s, cut(x, e[0], e[1])) for e in mine]
    found.sort(key=lambda f: -f[0])
    return [f[2] for f in found[:count]]


def soften(x, hz):
    f = np.fft.rfft(x)
    k = np.fft.rfftfreq(len(x), 1 / RATE)
    return np.fft.irfft(f / (1 + (k / hz) ** 4), len(x)).astype("float32")


def layer(*parts):
    out = np.zeros(max(len(p) + int(at * RATE) for p, at, _ in parts), "float32")
    for p, at, gain in parts:
        i = int(at * RATE)
        out[i:i + len(p)] += p * gain / (np.abs(p).max() + 1e-6)
    return out


def loop(x, seconds, cross=1.0):
    """makes the end run into the beginning"""
    n, c = int(seconds * RATE), int(cross * RATE)
    while len(x) < n + c:
        k = np.linspace(0, 1, c)
        x = np.concatenate([x[:-c], x[-c:] * np.sqrt(1 - k) + x[:c] * np.sqrt(k), x[c:]])
    k = np.linspace(0, 1, c)
    y = x[:n].copy()
    y[:c] = x[:c] * np.sqrt(k) + x[n:n + c] * np.sqrt(1 - k)
    return y.astype("float32")


# --- writing ---------------------------------------------------------------------------------------------------------

written = {}


def write(file, x, rate, squeeze):
    with sf.SoundFile(file, "w", rate, 1 if x.ndim == 1 else x.shape[1], format="OGG", subtype="VORBIS", compression_level=squeeze) as f:
        for i in range(0, len(x), 8192):   # libsndfile crashes on long pieces written at once
            f.write(x[i:i + 8192])


def put(name, takes, loud=0.6, rms=None):
    """name_0, name_1 ...; levelled so that all takes are equally loud"""
    for x in takes:
        x = x - x.mean()
        x = x * (rms / (np.sqrt((x ** 2).mean()) + 1e-6) if rms else loud / (np.abs(x).max() + 1e-6))
        x = np.tanh(x * 1.02) if rms else x
        i = written.get(name, 0)
        written[name] = i + 1
        write(OUT / f"{name}_{i}.ogg", x.astype("float32"), RATE, 0.55)


def several(pattern, numbers, step=1.0, longest=None):
    out = []
    for n in numbers:
        x = resample(trim(load(pattern % n)), step)
        out.append(x if longest is None else cut(x, 0, min(longest, len(x) / RATE)))
    return out


def materials():
    concrete, grass, snow, wood, carpet = (IMPACT + f"footstep_{k}_%03d.ogg" for k in ("concrete", "grass", "snow", "wood", "carpet"))
    rpg = RPG + "footstep%02d.ogg"
    gravel = best([ESC + "3-94344-A-25.wav", ESC + "4-117627-A-25.wav"], 4, least=0.08, most=0.6, gap=0.06)
    leaves = best([ESC + "3-94342-A-25.wav", ESC + "4-117630-A-25.wav"], 4, least=0.08, most=0.7, gap=0.06)
    soft, heavy = several(IMPACT + "impactSoft_medium_%03d.ogg", range(3)), several(IMPACT + "impactSoft_heavy_%03d.ogg", range(3))
    steps = {
        "stone": several(concrete, range(4)), "dirt": several(rpg, (0, 2, 4, 6), 0.92), "grass": several(grass, range(4)), "sand": [soften(x, 5200) for x in several(rpg, (1, 5, 7, 9), 0.82)],
        "gravel": gravel, "wood": several(wood, range(4)), "glass": several(IMPACT + "impactGlass_light_%03d.ogg", range(4), 0.9, 0.35), "wool": several(carpet, (0, 1, 3)),
        "metal": several(IMPACT + "impactMetal_light_%03d.ogg", range(4), 1.0, 0.4), "snow": several(snow, range(4)), "leaves": leaves,
        "water": several(MIX2 + "footstep_wet_%02d.ogg", (1, 2, 3)), "crystal": several(ITEMS + "item_gem_%02d.ogg", (1, 2, 3, 4), 1.1, 0.5)}
    dig = {
        "stone": several(IMPACT + "impactMining_%03d.ogg", range(4)), "dirt": [layer((x, 0, 1), (y, 0.01, 0.7)) for x, y in zip(steps["dirt"], heavy)], "grass": several(grass, (4, 1, 3), 0.84),
        "sand": several(rpg, (3, 8, 1), 0.74), "gravel": several(ITEMS + "stones_%02d.ogg", (1, 2, 3, 4), 1.05, 0.4), "wood": several(IMPACT + "impactWood_medium_%03d.ogg", range(4)),
        "glass": several(IMPACT + "impactGlass_medium_%03d.ogg", range(3), 1.0, 0.4), "wool": several(RPG + "cloth%d.ogg", (1, 2, 3), 1.1, 0.35), "metal": several(IMPACT + "impactMetal_medium_%03d.ogg", range(3), 1.0, 0.5),
        "snow": several(snow, (4, 1, 2), 0.85), "leaves": [resample(x, 1.12) for x in leaves[:3]], "water": several(WATER + "splash_%02d.ogg", (3, 5, 7), 1.0, 0.5), "crystal": several(ITEMS + "item_gem_%02d.ogg", (2, 3, 4), 0.9, 0.6)}
    rustle = load("old:leaf_rustle.wav")
    breaks = {
        "stone": several(BREAK + "rock_breaking_%02d.ogg", (1, 2, 3)), "dirt": [layer((a, 0, 1), (b, 0.02, 0.9), (c, 0.07, 0.8)) for a, b, c in zip(heavy, steps["dirt"], steps["dirt"][1:])],
        "grass": [layer((a, 0, 0.8), (b, 0.0, 1.0), (c, 0.08, 0.9)) for a, b, c in zip(heavy, steps["grass"], steps["grass"][1:])],
        "sand": [layer((a, 0, 0.6), (b, 0.0, 1.0), (c, 0.07, 0.8)) for a, b, c in zip(soft, steps["sand"], steps["sand"][1:])],
        "gravel": several(MIX2 + "stones_%02d.ogg", (1, 2, 3)), "wood": several(BREAK + "wood_breaking_%02d.ogg", (1, 2, 3, 4)), "glass": several(BREAK + "glass_breaking_%02d.ogg", (1, 2, 4, 5)),
        "wool": [layer((a, 0, 1), (b, 0.03, 0.8)) for a, b in zip(several(RPG + "cloth%d.ogg", (2, 3, 4), 1.0, 0.5), soft)], "metal": several(IMPACT + "impactMetal_heavy_%03d.ogg", range(3)),
        "snow": [layer((a, 0, 1), (b, 0.08, 0.8), (c, 0.0, 0.5)) for a, b, c in zip(steps["snow"], steps["snow"][1:], soft)], "leaves": [cut(rustle, a, a + 0.45, 0.2) for a in (0.1, 0.5, 0.9)],
        "water": several(WATER + "splash_%02d.ogg", (1, 2, 4)), "crystal": [layer((a, 0, 1), (b, 0.02, 0.7)) for a, b in zip(several(BREAK + "glass_falling_%02d.ogg", (1, 2, 3), 1.15, 0.8), several(ITEMS + "item_gem_%02d.ogg", (1, 3, 4), 0.8))]}
    place = {
        "stone": several(ITEMS + "item_stone_%02d.ogg", (1, 2, 3, 4)), "dirt": [layer((a, 0, 1), (b, 0, 0.6)) for a, b in zip(soft, steps["dirt"])], "grass": [layer((a, 0, 0.8), (b, 0, 1)) for a, b in zip(soft, steps["grass"])],
        "sand": [layer((a, 0, 0.7), (b, 0, 1)) for a, b in zip(soft, steps["sand"])], "gravel": gravel[:3], "wood": several(ITEMS + "item_wood_%02d.ogg", (1, 2, 3)) + several(IMPACT + "impactPlank_medium_%03d.ogg", (0, 2)),
        "glass": several(IMPACT + "impactGlass_light_%03d.ogg", (1, 3, 4)), "wool": several(RPG + "cloth%d.ogg", (4, 1), 0.95, 0.3), "metal": several(IMPACT + "impactPlate_light_%03d.ogg", range(3)), "snow": several(snow, (0, 3), 0.92),
        "leaves": leaves[1:4], "water": several(WATER + "splash_%02d.ogg", (6, 8), 1.0, 0.6), "crystal": several(ITEMS + "item_gem_%02d.ogg", (1, 4), 1.0, 0.7)}
    for name, takes in steps.items():
        put("step_" + name, takes, 0.42)
        put("land_" + name, [layer((a, 0, 1), (heavy[i % 3], 0.0, 0.8)) for i, a in enumerate(takes[:2])], 0.7)
    for kind, table, loud in (("dig", dig, 0.5), ("break", breaks, 0.8), ("place", place, 0.6)):
        for name, takes in table.items():
            put(f"{kind}_{name}", takes, loud)


def clips(numbers):
    return [ESC + n + ".wav" for n in numbers.split()]


def creatures():
    sheep = best(clips("1-121951-A-8 2-182508-A-8 2-182508-B-8 5-200329-A-8 5-200329-B-8 5-200329-C-8"), 4, least=0.3, most=1.6, drop=16)
    cow = best(clips("3-163727-A-3 4-181955-A-3 4-181955-B-3 4-213915-A-3 2-104877-A-3"), 3, least=0.6, most=3.0, drop=16)
    grunt = best(clips("2-158746-A-2 2-158746-B-2 2-158746-C-2 2-158746-D-2"), 4, least=0.12, most=1.0, drop=16)
    squeal = best(clips("1-260640-A-2 1-260640-B-2 1-260640-C-2"), 2, least=0.25, most=1.3, drop=14)
    hen = best(clips("4-232495-A-6 4-200330-A-6 4-200330-B-6 3-171281-A-6"), 4, least=0.1, most=1.2, drop=16)
    put("voice_sheep", sheep), put("hurt_sheep", [resample(x, 1.12) for x in sheep[:2]], 0.7), put("die_sheep", [resample(sheep[0], 0.8)], 0.7)
    put("voice_cow", cow), put("hurt_cow", [resample(cut(x, 0, min(0.9, len(x) / RATE), 0.2), 1.2) for x in cow[:2]], 0.7), put("die_cow", [resample(cow[0], 0.82)], 0.7)
    put("voice_boar", grunt), put("hurt_boar", squeal, 0.7), put("die_boar", [resample(squeal[0], 0.8)], 0.7)
    put("voice_deer", [resample(cut(x, 0, min(0.6, len(x) / RATE), 0.15), 0.78) for x in sheep[1:3]], 0.45), put("hurt_deer", [resample(sheep[1], 0.95)], 0.7), put("die_deer", [resample(sheep[2], 0.7)], 0.7)
    put("voice_hen", hen), put("hurt_hen", [resample(x, 1.2) for x in hen[:2]], 0.7), put("die_hen", [resample(hen[0], 0.85)], 0.7)
    squeak = several(BEAST1 + "cute_%02d.ogg", (2, 5, 8), 1.25, 0.6)
    put("hurt_hare", squeak[:2]), put("die_hare", squeak[2:])
    put("voice_wolf", several(BEAST1 + "%s.ogg", ("howl",)) + several(L + "MissLavs Sounds/angerdog%d.ogg", (1, 3), 0.95, 1.4)), put("hurt_wolf", several(BEAST1 + "barking_%02d.ogg", (1, 2), 1.1, 0.5), 0.7), put("die_wolf", several(L + "MissLavs Sounds/angerdog%d.ogg", (5,), 0.8, 1.4), 0.7)
    put("voice_trout", several(WATER + "bubble_%02d.ogg", (1, 2, 3)), 0.3), put("hurt_trout", several(WATER + "splash_%02d.ogg", (9, 10), 1.2, 0.5))
    put("voice_ghoul", several(BEAST1 + "monster_%02d.ogg", (1, 3, 5, 6))), put("hurt_ghoul", several(BEAST1 + "monster_%02d.ogg", (2, 4), 1.15, 0.8), 0.7), put("die_ghoul", several(BEAST2 + "die_%02d.ogg", (1, 3), 0.8), 0.7)
    put("voice_skeleton", [resample(x, 1.5) for x in several(BREAK + "wood_falling_%02d.ogg", (1, 2), 1.0, 1.2)] + several(ITEMS + "wood_%02d.ogg", (2, 4), 1.5, 0.8), 0.45)
    put("hurt_skeleton", several(BREAK + "wood_hit_%02d.ogg", (1, 2), 1.6, 0.5), 0.6), put("die_skeleton", [resample(load(BREAK + "wood_falling_01.ogg"), 1.3)], 0.7)
    put("voice_spider", several(BEAST1 + "bug_%02d.ogg", (1, 2, 3, 4)), 0.5), put("hurt_spider", several(BEAST2 + "bug_%02d.ogg", (6, 8), 1.2, 0.6), 0.65), put("die_spider", several(BEAST2 + "bug_%02d.ogg", (11,), 0.85), 0.65)
    chime = trim(load("old:geode_chime.wav"))
    put("voice_wisp", [cut(resample(chime, s), 0, 1.6, 1.2) for s in (1.0, 1.26, 1.5)], 0.35), put("hurt_wisp", several(ITEMS + "item_gem_%02d.ogg", (2, 4), 1.4)), put("die_wisp", [cut(resample(chime, 0.7), 0, 2.0, 1.4)], 0.5)
    put("hurt_player", several(BEAST1 + "hurt_%02d.ogg", (1, 2, 4), 1.0, 0.6), 0.6), put("die_player", several(BEAST2 + "die_%02d.ogg", (2,)), 0.65)


def effects(kinds):
    put("eat", several(BEAST1 + "eat_%02d.ogg", (1, 2, 3, 4), 1.0, 0.45), 0.5)
    put("pickup", several(MIX1 + "plop_%02d.ogg", (1, 2), 1.3, 0.25), 0.3)
    put("splash", several(WATER + "splash_%02d.ogg", (11, 12, 13, 14)), 0.7)
    put("fizz", several(ITEMS + "spell_fire_%02d.ogg", (3, 5), 1.2, 0.9), 0.45)
    put("door", several(RPG + "doorOpen_%d.ogg", (1, 2)) + several(RPG + "doorClose_%d.ogg", (1, 3)), 0.6)
    put("chest", several(MIX1 + "%s.ogg", ("wooded_box_open",)) + several(RPG + "creak%d.ogg", (1, 2), 1.0, 0.8), 0.5)
    boom = load(MIX1 + "explosion.ogg")
    put("explode", [layer((resample(boom, s), 0, 1), (several(BREAK + "rock_falling_%02d.ogg", (n,))[0], 0.15, 0.5)) for s, n in ((0.8, 1), (0.92, 4))], 0.95)
    put("fuse", several(ITEMS + "spell_fire_%02d.ogg", (1, 6), 1.1), 0.4)
    put("thunder", [cut(load(ESC + s), 0, 4.9, 1.2) for s in kinds["thunderstorm"][:3]] + [resample(trim(load(MIX2 + "thunder_01.ogg")), 0.9)], 0.9)
    put("bow", [layer((x, 0, 1), (y, 0.0, 0.5)) for x, y in zip(several(RPG + "%s.ogg", ("knifeSlice", "knifeSlice2"), 0.9), several(MIX1 + "spring_%02d.ogg", (3, 6), 1.2, 0.25))], 0.5)
    put("thud", several(IMPACT + "impactWood_light_%03d.ogg", (0, 2, 4)), 0.5)
    put("click", several(FACE + "click_%03d.ogg", (1, 2)), 0.25)
    put("craft", several(RPG + "%s.ogg", ("chop",)) + several(MIX1 + "tools_%02d.ogg", (1, 3), 1.0, 0.5), 0.5)
    put("snap", several(RPG + "%s.ogg", ("metalClick", "metalLatch"), 1.1), 0.5)
    put("timber", [layer((load("old:tree_creak.wav"), 0, 0.6), (load("old:tree_fall.wav"), 0.5, 0.9), (load("old:tree_crash.wav"), 1.9, 1.0))], 0.8)
    put("drip", [cut(load("old:cave_drip.wav"), a, b, 0.3) for a, b, _ in events(load("old:cave_drip.wav"), drop=22, least=0.1, most=1.6)[:3]] or [trim(load("old:cave_drip.wav"))], 0.4)
    put("rockfall", [trim(load("old:stone_crumble.wav"))], 0.5)


def ambience(kinds):
    def free(kind, count):
        """clips of one kind whose own licence is CC0"""
        return [ESC + n for n in kinds[kind]][:count]
    put("bird", [cut(load(s), 0, 4.9, 0.8) for s in free("chirping_birds", 6)], rms=0.05)
    put("crow", best(free("crow", 6), 3, least=0.2, most=1.5, drop=14), 0.35)
    put("frog", [cut(load(s), 0, 4.9, 0.8) for s in free("frog", 2)], rms=0.05)
    put("fire", [cut(load(s), 0, 4.9, 0.6) for s in free("crackling_fire", 3)], rms=0.05)
    put("wave", [cut(load(s), 0, 4.9, 1.6) for s in free("sea_waves", 4)], rms=0.07)
    put("loop_night", [loop(load(free("crickets", 9)[k]), 8.0) for k in (0, 3)], rms=0.035)
    put("loop_rain", [loop(load(L + "30-cc0-sfx-loops/rain.ogg"), 10.0)], rms=0.09)
    put("loop_cave", [loop(layer((load("old:cave_wind.wav"), 0, 1), (load("old:cave_rumble.wav"), 0, 0.5)), 8.0, 1.5)], rms=0.05)
    put("loop_water", [loop(soften(load(WATER + "loop_water_01.ogg"), 700), 8.0)], rms=0.07)


TRACKS = {   # file name: source
    "title": "music40:rise-of-the-early-dawn/rise_of_the_early_dawn.mp3", "day_1": "music22:quiet-village-collection/quiet_village/Quiet Village/04 HoliznaCC0 - Quiet Village 1.ogg",
    "day_2": "music22:quiet-village-collection/quiet_village/Quiet Village/02 HoliznaCC0 - Quiet Village 3.ogg", "day_3": "music22:quiet-village-collection/quiet_village/Quiet Village/03 HoliznaCC0 - Quiet Village 4.ogg",
    "day_4": "music16:emotional-piano-0/emotional_piano_solo_0.ogg", "night_1": "music32:crickets-general-calm-ambient-music/crickets_3.mp3", "night_2": "music30:cathedral-in-the-forest-ambient-loop/forest_2_0.ogg",
    "deep_1": "music15:drifting-0/drifting_0.ogg", "deep_2": "music29:ambient-soundscape/ambient_soundscape_1.mp3"}


def music():
    folder = OUT.parent / "music"
    folder.mkdir(exist_ok=True)
    for name, source in TRACKS.items():
        x = load(source, mono=False, rate=44100)[:200 * 44100]
        n = 44100 * 4
        x[-n:] *= np.linspace(1, 0, n)[:, None] ** 2
        x *= 0.085 / np.sqrt((x ** 2).mean())
        write(folder / f"{name}.ogg", np.tanh(x), 44100, 0.75)


def read_licences():
    """ESC-50 names the licence of every single clip; only those under CC0 are taken"""
    import csv
    free = set(re.findall(r"\[(\d-\d+-[A-Z])\.ogg\][^\n]*\[CC0\]", fetch("esc:LICENSE").read_text(encoding="utf-8", errors="replace")))
    kinds = {}
    for row in csv.DictReader(open(fetch("esc:meta/esc50.csv"))):
        if "-".join(row["filename"][:-4].split("-")[:3]) in free:
            kinds.setdefault(row["category"], []).append(row["filename"])
    return kinds, free


def credits(free):
    lines = {m[0]: m[1] for m in re.findall(r"\[(\d-\d+-[A-Z])\.ogg\]: clip derived from ([^\n]*)", fetch("esc:LICENSE").read_text(encoding="utf-8", errors="replace"))}
    out = ["Every sound and every piece of music in this folder and in ../music is a recording released under CC0 1.0 (public",
           "domain, https://creativecommons.org/publicdomain/zero/1.0/). Credit is not required; here it is all the same.",
           "The files were cut, levelled and mixed by tools/sounds/make.py, which lists what became of each recording.", "",
           "Kenney (kenney.nl): Impact Sounds, RPG Audio, Interface Sounds",
           "rubberduck (opengameart.org): 100 CC0 SFX 1 and 2, 80 CC0 RPG SFX, 80 CC0 creature SFX 1 and 2, 75 CC0 breaking,",
           "    falling and hit SFX, 40 CC0 water, splash and slime SFX, 30 CC0 SFX loops",
           "MissLavs (dog growls); collected by lavender.pet and in github.com/Robj1925/free-sfx-library", "",
           "Music, from opengameart.org by way of github.com/zuujis-cc0:"]
    out += ["    %-10s %s" % (n, s.split(":", 1)[1]) for n, s in TRACKS.items()]
    out += ["", "Freesound recordings from the ESC-50 collection (github.com/karolpiczak/ESC-50), only clips marked CC0:"]
    for s in sorted(used):
        if s.startswith("esc:audio/"):
            key = "-".join(s[10:-4].split("-")[:3])
            assert key in free, s + " is not CC0"
            out.append("    " + lines[key])
    out += ["", "Freesound recordings that came with earlier versions of the game:"]
    out += ["    " + l for l in (
        "timber tree falling 1 by matt_beer (freesound.org/s/515313)", "knakande trad 1 by Ryding (freesound.org/s/94359)", "Forest, close up of trees rustling by Anya_Media (freesound.org/s/523389)",
        "Water Dripping (Large Echo) by editor_adp (freesound.org/s/162116)", "archi_soundscape_cavern3 by ElanHickler (freesound.org/s/38963)", "Cinematic Deep Bass Rumble by mmasonghi (freesound.org/s/321812)",
        "Crystal glass (pitch E) 2 long sustains by esoonchia (freesound.org/s/839945)", "RockFall1b by AlanCat (freesound.org/s/381645)")]
    (OUT / "CREDITS.txt").write_text("\n".join(out) + "\n", encoding="utf-8")


def sheet(folder):
    from PIL import Image
    folder = Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    for f in sorted(OUT.glob("*.ogg")):
        x, _ = sf.read(f, dtype="float32")
        n, h = 1024, 256
        x = np.pad(x, (0, max(0, n + h - len(x))))
        s = np.abs(np.stack([np.fft.rfft(x[i:i + n] * np.hanning(n)) for i in range(0, len(x) - n, h)]))[:, :256]
        v = np.clip((20 * np.log10(s + 1e-6) + 45) / 75, 0, 1)
        Image.fromarray((v.T[::-1] * 255).astype("uint8")).save(folder / (f.stem + ".png"))


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for f in OUT.glob("*.ogg"):
        f.unlink()
    kinds, free = read_licences()
    materials(), creatures(), effects(kinds), ambience(kinds), music(), credits(free)
    print(sum(written.values()), "sounds,", len(TRACKS), "pieces of music,", sum(f.stat().st_size for d in ("sounds", "music") for f in (OUT.parent / d).glob("*.ogg")) // 1024, "KB")
    if "--sheet" in sys.argv:
        sheet(sys.argv[sys.argv.index("--sheet") + 1])
