# Diagnoses whether a text column holds correct UTF-8 or mojibake.
#
# Console output cannot answer that question: a terminal with the wrong code page
# mangles correct data on the way to the screen, and mangled data can look fine on
# a terminal that mangles it back. Only the codepoints settle it.
#
#   python tools\checkenc.py "SELECT employee_code, full_name FROM employees"

import sqlite3
import sys
from pathlib import Path

DB = Path(__file__).resolve().parent.parent / "build-win" / "database" / "demo.sqlite"


def describe(value: str) -> str:
    points = " ".join(f"U+{ord(c):04X}" for c in value[:6])

    # The definitive test, not a heuristic: mojibake here is UTF-8 bytes that were
    # decoded as Latin-1. Encoding back to Latin-1 and decoding as UTF-8 undoes
    # exactly that, and succeeds only when it really happened.
    #
    # An earlier version counted characters in the U+1Exx Vietnamese block and
    # called anything else mojibake. That fires on correct data: "Hoang Van Dung"
    # written properly uses a-grave U+00E0, a-breve U+0103 and u-tilde U+0169,
    # none of which are in U+1Exx. A check that fails on correct input is worse
    # than no check.
    verdict = "ok"
    repaired = None
    try:
        candidate = value.encode("latin-1").decode("utf-8")
        if candidate != value:
            verdict = "MOJIBAKE"
            repaired = candidate
    except (UnicodeEncodeError, UnicodeDecodeError):
        pass  # not representable as Latin-1, or not valid UTF-8 -- so not this fault

    line = f"{verdict:9} len={len(value):3}  {points}"
    if repaired:
        line += f"\n           should be: {repaired!r}"
    return line


def main() -> int:
    if len(sys.argv) < 2:
        print('usage: python tools/checkenc.py "<SQL>"', file=sys.stderr)
        return 2
    conn = sqlite3.connect(f"file:{DB.as_posix()}?mode=ro", uri=True, timeout=5)
    try:
        for row in conn.execute(sys.argv[1]):
            head = str(row[0])
            for value in row[1:]:
                if isinstance(value, str) and value:
                    print(f"  {head:8} {value!r}")
                    print(f"           {describe(value)}")
    finally:
        conn.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
