#!/usr/bin/env python3
"""Plays the packed game on a Windows machine without a graphics card, as GitHub's are, and keeps the pictures.

    python tests/play_windows.py <Blockcraft folder> <folder for pictures>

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


def ask(url, data=None):
    headers = {"User-Agent": "blockcraft-ci", "Accept": "application/vnd.github+json"}
    if TOKEN:
        headers["Authorization"] = f"Bearer {TOKEN}"
    request = urllib.request.Request(url, json.dumps(data).encode() if data else None, headers)
    return json.load(urllib.request.urlopen(request, timeout=60))


def say(title, text, level="notice"):
    """a note on the page of the run; GitHub keeps about 4000 characters"""
    text = text[-3800:]
    print(text)
    print(f"::{level} title={title}::" + text.replace("%", "%25").replace("\r", "").replace("\n", "%0A"), flush=True)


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


def main():
    game, out = pathlib.Path(sys.argv[1]).resolve(), pathlib.Path(sys.argv[2]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    mesa = add_mesa(game)
    home = pathlib.Path(tempfile.mkdtemp()) / "Jörg Ω игрок 世界"
    env = {**os.environ, "BLOCKCRAFT_HOME": str(home), "GALLIUM_DRIVER": "llvmpipe"}
    start = time.time()
    try:
        run = subprocess.run([str(game / "Blockcraft.exe"), "--verbose", "--size", "960x540", "--script", str(ROOT / "tests/scripts/smoke.txt")],
                             cwd=out, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=1500)
        end, output = f"exit code {run.returncode}", run.stdout
    except subprocess.TimeoutExpired as e:
        end, output = "still running after 25 minutes", e.stdout or b""
    log = home / "log.txt"
    text = log.read_text("utf-8", "replace") if log.exists() else "(no log)"
    (out / "log.txt").write_text(text, "utf-8")
    pictures = sorted(out.glob("*.png"))
    good = end == "exit code 0" and len(pictures) >= 7
    say("Played on Windows", f"{mesa}, {end}, {time.time() - start:.0f} s, {len(pictures)} pictures\n{output.decode('utf-8', 'replace')}\n--- log\n{text}", "notice" if good else "error")
    if TOKEN and os.environ.get("GITHUB_REPOSITORY"):
        names = []
        for p in pictures:
            try:
                blob = ask(f"https://api.github.com/repos/{os.environ['GITHUB_REPOSITORY']}/git/blobs", {"content": base64.b64encode(p.read_bytes()).decode(), "encoding": "base64"})
                names.append(f"{p.name} {blob['sha']}")
            except OSError as e:
                names.append(f"{p.name}: {e}")
        say("Pictures as Git objects", "\n".join(names))
    return not good


if __name__ == "__main__":
    sys.exit(main())
