#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Build build/boot.bin. Needs asm6809 (https://www.6809.org.uk/asm6809/), either on
the PATH or unpacked under tools/asm6809/. Fails if a fixed address is wrong or if
anything overlaps, and reports the address range of the calibration code."""
import hashlib
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC, OUT = ROOT / "src", ROOT / "build"
BASE, SIZE = 0xF000, 4096

# docs/SPEC.md sections 6 and 7.1, kept apart from the ORGs in the source on purpose.
# "=" means the code starts here, ">" that a jump to the label is here.
FIXED = {
    0xF000: "=reset", 0xF013: "=verify", 0xF037: "=fillsec", 0xF058: "=wrtrack",
    0xF066: "=restore", 0xF07D: "=stepin", 0xF086: "=stepout", 0xF08F: "=force",
    0xF0A7: "=delay", 0xF0F0: "=cold", 0xF1BB: "=silence", 0xF33C: "=scan",
    0xF448: "=rdsec", 0xF476: "=wrsec", 0xF4A4: "=seek", 0xF4C6: "=motoron",
    0xF4D6: "=motoroff", 0xF4DF: "=tick", 0xF514: ">pitch", 0xF52D: "=starttk",
    0xF541: "=quiet", 0xF55B: ">copy", 0xF564: ">exchang", 0xF571: "=calib",
    0xF5E7: ">filter", 0xF5F1: "=freqs", 0xF6DD: "=volumes",
    0xF77D: "=DEPTHTB", 0xF7FD: "=ENVTB", 0xF84D: "=VIBTB", 0xF94D: "=PITCHTB",
    0xFB4D: "=FONTTB", 0xFB68: "=KEYTB", 0xFB88: "=AREATB", 0xFBD4: "=MASKTB",
    0xFBF8: "=VELTB",
}
VECTORS = {0xFFF0: "reset", 0xFFF2: "reset", 0xFFF4: "reset", 0xFFF6: "OSFIRQ",
           0xFFF8: "OSIRQ", 0xFFFA: "reset", 0xFFFC: "cmddone", 0xFFFE: "reset"}
VALUES = {"OSIRQ": 0x8008, "OSFIRQ": 0x800B, "OSENTRY": 0x800E}


def assembler():
    local = sorted((ROOT / "tools" / "asm6809").glob("**/asm6809*.exe"))
    found = shutil.which("asm6809") or (local and str(local[-1]))
    return found or sys.exit("build: asm6809 not found (see src/build.py)")


def read_hex(path):
    """The bytes of an Intel HEX file by address. Two bytes for one address is an overlap."""
    mem, clashes = {}, set()
    for line in path.read_text().split():
        rec = bytes.fromhex(line[1:])
        assert line[0] == ":" and sum(rec) & 0xFF == 0, "bad HEX record"
        count, addr, kind = rec[0], rec[1] << 8 | rec[2], rec[3]
        if kind == 0:
            for a, b in enumerate(rec[4:4 + count], addr):
                if a in mem:
                    clashes.add(a)
                mem[a] = b
    return mem, clashes


def main():
    OUT.mkdir(exist_ok=True)
    (OUT / "boot.bin").unlink(missing_ok=True)  # a failed build leaves no stale ROM
    tables = OUT / "tables.asm"
    tables.write_text(subprocess.run([sys.executable, str(SRC / "gen_tables.py")],
                                     check=True, capture_output=True, text=True).stdout)
    files = {k: OUT / f"boot.{k}" for k in ("hex", "lst", "sym")}
    if subprocess.run([assembler(), "-H", "-o", str(files["hex"]), "-l", str(files["lst"]),
                       "-s", str(files["sym"]), str(SRC / "boot.asm"), str(tables)]).returncode:
        sys.exit("build: assembly failed")

    mem, clashes = read_hex(files["hex"])
    sym = {m[1]: int(m[2]) for m in
           re.finditer(r"^(\w+)\s+equ\s+(\d+)", files["sym"].read_text(), re.M)}

    def word(a):
        return mem.get(a, 0) << 8 | mem.get(a + 1, 0)

    errors = [f"overlap at ${a:04X}" for a in sorted(clashes)]
    errors += [f"byte outside the ROM at ${a:04X}" for a in mem if not BASE <= a < BASE + SIZE]
    errors += [f"{n} is not ${v:04X}" for n, v in VALUES.items() if sym.get(n) != v]
    for addr, what in FIXED.items():
        name = what[1:]
        if what[0] == "=" and sym.get(name) != addr:
            errors.append(f"{name} is at ${sym.get(name, 0):04X}, not ${addr:04X}")
        if what[0] == ">" and (mem.get(addr) != 0x7E or word(addr + 1) != sym.get(name)):
            errors.append(f"no jump to {name} at ${addr:04X}")
        if addr not in mem:
            errors.append(f"nothing at ${addr:04X} ({name})")
    for addr, name in VECTORS.items():
        if word(addr) != sym.get(name):
            errors.append(f"vector ${addr:04X} is not {name}")
    first, last = sym["calbeg"], sym["calend"] - 1
    if first != sym["calib"] or any(a not in mem for a in range(first, last + 1)):
        errors.append("the calibration code is not one block")
    if errors:
        sys.exit("build: FAILED\n  " + "\n  ".join(errors))

    rom = bytes(mem.get(a, 0xFF) for a in range(BASE, BASE + SIZE))
    assert len(rom) == SIZE
    (OUT / "boot.bin").write_bytes(rom)
    print(f"build/boot.bin: {SIZE} bytes, {SIZE - len(mem)} unused")
    print(f"sha256 {hashlib.sha256(rom).hexdigest()}")
    print(f"calibration code: ${first:04X}-${last:04X}")


if __name__ == "__main__":
    main()
