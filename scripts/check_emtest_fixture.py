#!/usr/bin/env python3
"""Door#10: EMTest emmodel must use relative paths and ship a readable .s2p."""
from __future__ import annotations

import re
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EM = ROOT / "tests/data/EMTest/cmim_2u3_tm1fix/cmim_2u3_tm1fix.emmodel.room"
S2P = ROOT / "tests/data/EMTest/cmim_2u3_tm1fix/cmim_2u3_tm1fix.s2p"
LAYOUT = ROOT / "tests/data/EMTest/cmim_2u3_tm1fix/cmim_2u3_tm1fix.layout.room"


def decompress_roomz(path: Path) -> bytes:
    raw = path.read_bytes()
    if not raw.startswith(b"ROOMZ"):
        return raw
    for i in range(5, min(64, len(raw))):
        if raw[i] != 0x78:
            continue
        try:
            return zlib.decompress(raw[i:])
        except zlib.error:
            continue
    raise RuntimeError(f"cannot decompress ROOMZ: {path}")


def main() -> int:
    fail = 0

    def ok(msg: str) -> None:
        print(f"OK: {msg}")

    def bad(msg: str) -> None:
        nonlocal fail
        print(f"FAIL: {msg}", file=sys.stderr)
        fail = 1

    if not EM.is_file():
        bad(f"missing {EM}")
        return 1
    if not S2P.is_file():
        bad(f"missing Touchstone fixture {S2P}")
    else:
        text = S2P.read_text(encoding="utf-8", errors="replace")
        if "# " not in text[:200] and not text.lstrip().startswith("!"):
            bad("s2p does not look like Touchstone")
        else:
            ok(f"Touchstone present ({S2P.stat().st_size} bytes)")

    if not LAYOUT.is_file():
        bad(f"missing layout {LAYOUT}")
    else:
        ok("layout.room present")

    data = decompress_roomz(EM)
    strings = [m.decode("ascii", "ignore") for m in re.findall(rb"[ -~]{4,}", data)]
    joined = "\n".join(strings)

    if "cmim_2u3_tm1fix.s2p" not in joined:
        bad("emmodel payload missing relative snpPath cmim_2u3_tm1fix.s2p")
    else:
        ok("emmodel references cmim_2u3_tm1fix.s2p")

    if "cmim_2u3_tm1fix.layout.room" not in joined:
        bad("emmodel payload missing relative layoutPath")
    else:
        ok("emmodel references cmim_2u3_tm1fix.layout.room")

    abs_hits = [
        s
        for s in strings
        if re.search(r"[A-Za-z]:/(Users|home)/", s) or s.startswith("C:/Users/")
    ]
    # Filter noise: only path-like strings
    abs_hits = [s for s in abs_hits if "/" in s and (".s2p" in s or ".room" in s or ".py" in s or ".xml" in s)]
    if abs_hits:
        bad("emmodel still has absolute user paths:\n  " + "\n  ".join(abs_hits[:8]))
    else:
        ok("no absolute C:/Users paths in emmodel payload")

    return fail


if __name__ == "__main__":
    sys.exit(main())
