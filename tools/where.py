#!/usr/bin/env python3
"""Names the functions in the crash report of a player's log.txt.

    python3 tools/where.py <Blockcraft.pdb> <log.txt>

The .pdb file lies beside Blockcraft.exe after a build; it has to be of the same build as the player's (the first line of the
log names the commit, and building that commit again gives the same program).
"""
import bisect
import pathlib
import re
import struct
import sys


class Pdb:
    """just enough of Microsoft's format to read the list of public symbols"""

    def __init__(self, data):
        size, _, _, bytes_, _, at = struct.unpack_from("<6I", data, 32)
        self.data, self.size = data, size
        blocks = struct.unpack_from(f"<{-(-bytes_ // size)}I", data, at * size)
        directory = self.join(blocks, bytes_)
        count = struct.unpack_from("<I", directory)[0]
        sizes = [0 if s == 0xFFFFFFFF else s for s in struct.unpack_from(f"<{count}I", directory, 4)]
        self.streams, at = [], 4 + 4 * count
        for s in sizes:
            n = -(-s // size)
            self.streams.append((struct.unpack_from(f"<{n}I", directory, at), s))
            at += 4 * n

    def join(self, blocks, length):
        return b"".join(self.data[b * self.size:(b + 1) * self.size] for b in blocks)[:length]

    def symbols(self):
        """[(address from the start of the program, name)], sorted"""
        dbi = self.join(*self.streams[3])
        records = struct.unpack_from("<H", dbi, 20)[0]
        parts = struct.unpack_from("<5I", dbi, 24)                       # modules, contributions, section map, sources, types
        extra = 64 + sum(parts) + struct.unpack_from("<I", dbi, 52)[0]   # after the type server map and the names for edit-and-continue
        headers = self.join(*self.streams[struct.unpack_from("<H", dbi, extra + 10)[0]])
        sections = [struct.unpack_from("<I", headers, i + 12)[0] for i in range(0, len(headers), 40)]
        out, at, data = [], 0, self.join(*self.streams[records])
        while at + 4 <= len(data):
            length, kind = struct.unpack_from("<2H", data, at)
            if kind == 0x110E:
                _, offset, section = struct.unpack_from("<2IH", data, at + 4)
                if 0 < section <= len(sections):
                    out.append((sections[section - 1] + offset, data[at + 14:data.index(b"\0", at + 14)].decode()))
            at += length + 2
        return sorted(out)


def readable(name):
    """_ZN2bc3App5frameEf -> bc::App::frame; good enough to find the place"""
    m = re.match(r"_ZNK?", name)
    if not m:
        return re.sub(r"^_Z\d+(\w+?)[A-Z].*$", r"\1", name)
    parts, at = [], m.end()
    while at < len(name) and (n := re.match(r"\d+", name[at:])):
        at += n.end()
        parts.append(name[at:at + int(n.group())])
        at += int(n.group())
    return "::".join("(anonymous)" if p.startswith("_GLOBAL__N") else p for p in parts) or name


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    symbols = Pdb(pathlib.Path(sys.argv[1]).read_bytes()).symbols()
    starts = [s[0] for s in symbols]
    for line in pathlib.Path(sys.argv[2]).read_text("utf-8", "replace").splitlines():
        m = re.search(r"\* .*\+0x([0-9a-f]+)$", line)
        if m:
            address = int(m.group(1), 16)
            i = bisect.bisect(starts, address) - 1
            if i >= 0:
                line += f"  {readable(symbols[i][1])} + 0x{address - symbols[i][0]:x}"
        print(line)


if __name__ == "__main__":
    main()
