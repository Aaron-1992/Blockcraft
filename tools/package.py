#!/usr/bin/env python3
"""Packs the game for players: the program, its assets, a short explanation.

    python3 tools/package.py <Blockcraft.exe> <file.zip>
"""
import pathlib
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
README = """Blockcraft
==========

Unpack everything, then start Blockcraft.exe. The folder "assets" has to stay beside it.

Needs Windows 10 or later (64 bit) and a graphics card with OpenGL 4.5. A laptop with two graphics chips uses the fast one.

Walk W A S D    jump SPACE    sneak SHIFT    sprint CTRL
dig LEFT BUTTON    use, place RIGHT BUTTON    pick a block MIDDLE BUTTON
inventory E    drop Q    fly in creative mode SPACE twice
picture F2    camera F5    hide the interface F1    technical details F3

The first start of a new world takes a few seconds: its planet is simulated once.

Worlds, settings, pictures and the log are kept in %APPDATA%\\Blockcraft
(paste that into the address bar of the Explorer). Something went wrong? log.txt in that folder says what.
"""


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    exe, target = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    files = sorted(p for p in (ROOT / "assets").rglob("*") if p.is_file())
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.write(exe, "Blockcraft/Blockcraft.exe")
        z.writestr("Blockcraft/README.txt", README.replace("\n", "\r\n"))
        for p in files:
            stored = p.suffix in (".png", ".ogg")   # packed already
            z.write(p, f"Blockcraft/{p.relative_to(ROOT).as_posix()}", zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED)
    print(f"{target}: {target.stat().st_size / 1e6:.1f} MB, {len(files) + 2} files")


if __name__ == "__main__":
    main()
