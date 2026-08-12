# Read-only query helper for the live database.
#
# sqlite3 running inside WSL cannot read this file while the server has it open:
# the database is in WAL mode and the lock does not survive the /mnt/c boundary,
# so the read fails with "disk I/O error (10)". That matters because M4 and M7
# both need to look at the outbox *while* the server is running -- stopping it
# first would destroy the state being observed.
#
# Python on Windows opens the same file through the same filesystem the server
# uses, so WAL works as designed.
#
#   python tools\dbq.py "SELECT id, event_type, sent_at FROM outbox"
#   python tools\dbq.py "SELECT count(*) FROM outbox WHERE sent_at IS NULL"

import sqlite3
import sys
from pathlib import Path

DB = Path(__file__).resolve().parent.parent / "build-win" / "database" / "demo.sqlite"


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: python tools/dbq.py \"<SQL>\"", file=sys.stderr)
        return 2
    if not DB.exists():
        print(f"database not found: {DB}", file=sys.stderr)
        return 1

    # Read-only, so a bad query here can never damage what it is inspecting.
    conn = sqlite3.connect(f"file:{DB.as_posix()}?mode=ro", uri=True, timeout=5)
    try:
        cur = conn.execute(sys.argv[1])
        names = [d[0] for d in cur.description] if cur.description else []
        if names:
            print(" | ".join(names))
            print("-" * 60)
        for row in cur:
            print(" | ".join("" if v is None else str(v) for v in row))
    finally:
        conn.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
