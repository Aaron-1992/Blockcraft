#!/usr/bin/env python3
"""Tests and plays the packed game on a Windows machine without a graphics card, as GitHub's are, and keeps the pictures.

    python tests/play_windows.py <Blockcraft folder> <folder with bc_tests.exe and Blockcraft.pdb> <folder for pictures>

Mesa's software OpenGL is put beside the program. The user folder gets a name in several scripts, because players have such
names too. With GITHUB_TOKEN and GITHUB_REPOSITORY set, the pictures are also stored as loose Git objects, which the API hands
out where artifacts cannot be downloaded; nothing refers to them, so they are cleaned up by themselves.
"""
import base64
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOKEN = os.environ.get("GITHUB_TOKEN")
NOTE = 3800   # GitHub keeps about 4000 characters


def ask(url, data=None):
    headers = {"User-Agent": "blockcraft-ci", "Accept": "application/vnd.github+json"}
    if TOKEN:
        headers["Authorization"] = f"Bearer {TOKEN}"
    request = urllib.request.Request(url, json.dumps(data).encode() if data else None, headers)
    return json.load(urllib.request.urlopen(request, timeout=60))


def say(title, text, good=True):
    """notes on the page of the run, readable through the API where the log is not"""
    for i in range(0, min(len(text), NOTE * 3), NOTE):
        part = text[i:i + NOTE].replace("%", "%25").replace("\r", "").replace("\n", "%0A")
        print(f"::{'notice' if good else 'error'} title={title}{f' ({i // NOTE + 1})' if i else ''}::{part}", flush=True)


def run(command, limit, **options):
    """(what it printed, how it ended, whether that was well)"""
    start = time.time()
    try:
        p = subprocess.run([str(c) for c in command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=limit, **options)
        out, end, good = p.stdout, f"exit code {p.returncode if p.returncode < 1 << 16 else hex(p.returncode)}", p.returncode == 0
    except subprocess.TimeoutExpired as e:
        out, end, good = e.stdout or b"", "stopped, took too long", False
    return out.decode("utf-8", "replace"), f"{end}, {time.time() - start:.0f} s", good


def add_mesa(game):
    release = ask("https://api.github.com/repos/pal1000/mesa-dist-win/releases/latest")
    asset = next(a for a in release["assets"] if a["name"].startswith("mesa3d-") and a["name"].endswith("-release-msvc.7z"))
    with tempfile.TemporaryDirectory() as t:
        archive = pathlib.Path(t) / "mesa.7z"
        urllib.request.urlretrieve(asset["browser_download_url"], archive)
        subprocess.run(["7z", "x", "-y", f"-o{t}", str(archive)], check=True, stdout=subprocess.DEVNULL)
        for name in ("opengl32.dll", "libgallium_wgl.dll", "libglapi.dll"):
            if (pathlib.Path(t) / "x64" / name).exists():
                shutil.copy(pathlib.Path(t) / "x64" / name, game)
    return asset["name"]


def test(tools):
    out, end, good = run([tools / "bc_tests.exe"], 600)
    say("Tests on Windows", f"{end}\n{out}", good)
    return good


def play(game, tools, pictures):
    mesa = add_mesa(game)
    home = pathlib.Path(tempfile.mkdtemp()) / "Jörg Ω игрок 世界"
    script = ROOT / "tests/scripts/smoke.txt"
    out, end, good = run([game / "Blockcraft.exe", "--verbose", "--size", "960x540", "--script", script], 1500, cwd=pictures,
                   env={**os.environ, "BLOCKCRAFT_HOME": str(home), "GALLIUM_DRIVER": "llvmpipe"})
    log = home / "log.txt"
    if log.exists():
        shutil.copy(log, pictures)
        named = run([sys.executable, ROOT / "tools/where.py", tools / "Blockcraft.pdb", log], 60, env={**os.environ, "PYTHONIOENCODING": "utf-8"})[0]
    else:
        named = f"(no log)\n{out}"
    wanted = sum(line.startswith("shot ") for line in script.read_text("utf-8").splitlines())
    taken = sorted(pictures.glob("*.png"))
    good = good and len(taken) == wanted
    say("Played on Windows", f"{mesa}, {end}, {len(taken)} of {wanted} pictures\n{named}", good)
    if TOKEN and os.environ.get("GITHUB_REPOSITORY"):
        objects = f"https://api.github.com/repos/{os.environ['GITHUB_REPOSITORY']}/git/blobs"
        lines = []
        for p in taken:
            try:
                lines.append(f"{p.name} {ask(objects, {'content': base64.b64encode(p.read_bytes()).decode(), 'encoding': 'base64'})['sha']}")
            except OSError as e:
                lines.append(f"{p.name}: {e}")
        say("Pictures as Git objects", "\n".join(lines) or "none")
    return good


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    game, tools, pictures = (pathlib.Path(a).resolve() for a in sys.argv[1:])
    pictures.mkdir(parents=True, exist_ok=True)
    return 0 if all([test(tools), play(game, tools, pictures)]) else 1


if __name__ == "__main__":
    sys.exit(main())
