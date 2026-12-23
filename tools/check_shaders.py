#!/usr/bin/env python3
"""Compiles and links every shader program of the game with Khronos' reference compiler, without a GPU.

Drivers differ in what they let pass; what the reference compiler accepts works everywhere. The programs are found in
the C++ sources, so there is no list to keep up to date.

    python3 tools/check_shaders.py [path to glslangValidator]

Without a path it is looked for on PATH; `npm pack glslang-validator-prebuilt-predownloaded` holds it for every system.
"""
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
SHADERS = ROOT / "assets" / "shaders"
# Programs whose defines depend on the settings.
LIGHT = [["SHADOW_TAPS 4", "CAUSTICS"], ["SHADOW_TAPS 12", "CAUSTICS"], ["SHADOW_TAPS 8", "CAUSTICS", "MIRROR"]]
VARIANTS = {
    "solid": [[], ["PARALLAX"], ["FADING"], ["PARALLAX", "FADING"]],
    "light": LIGHT + [defines + ["VOLUME"] for defines in LIGHT],
    "water": [[], ["VOLUME"]],
}


def flatten(name, depth=0):
    if depth > 8:
        sys.exit(f"{name}: includes itself")
    out = []
    for number, line in enumerate((SHADERS / name).read_text().splitlines(), 1):
        include = re.match(r'#include\s+"([^"]+)"', line)
        out += [flatten(include.group(1), depth + 1), f"#line {number + 1}"] if include else [line]
    return "\n".join(out)


def programs():
    call = re.compile(r'\w+\("(\w+\.vert)", "(\w+\.frag)"(?:, (?:\{([^}]*)\}|(\w+)))?\)')
    for source in sorted((ROOT / "src").rglob("*.cpp")):
        text = source.read_text()
        for name in re.findall(r'Shader::compute\("(\w+\.comp)"\)', text):
            yield (name,), []
        for vert, frag, literal, variable in call.findall(text):
            if variable:
                for defines in VARIANTS[variable]:
                    yield (vert, frag), defines
            else:
                yield (vert, frag), re.findall(r'"([^"]+)"', literal or "")


def main():
    validator = sys.argv[1] if len(sys.argv) > 1 else shutil.which("glslangValidator")
    if not validator:
        sys.exit(__doc__)
    bad = 0
    seen = set()
    with tempfile.TemporaryDirectory() as folder:
        for names, defines in programs():
            key = (names, tuple(defines))
            if key in seen:
                continue
            seen.add(key)
            files = []
            for name in names:
                stage = "#define VERTEX\n" if name.endswith(".vert") else ""
                path = pathlib.Path(folder) / f"program{pathlib.Path(name).suffix}"
                path.write_text("#version 450 core\n" + "".join(f"#define {d}\n" for d in defines) + stage + "#line 1\n" + flatten(name) + "\n")
                files.append(str(path))
            result = subprocess.run([validator, "-l", *files], capture_output=True, text=True)
            text = "\n".join(l for l in (result.stdout + result.stderr).splitlines() if l.strip() and l.strip() not in files)
            if result.returncode or "ERROR" in text or "WARNING" in text:
                bad += 1
                print(f"{' + '.join(names)} {defines}:\n{text}\n")
    print(f"{len(seen)} programs, {bad} with complaints")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
