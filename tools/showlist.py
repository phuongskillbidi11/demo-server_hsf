# Prints GET /api/user_list as a readable table.
#
# Written in Python rather than PowerShell because the Windows console code page
# mangles Vietnamese on the way to the screen, which makes correct data look
# broken and wastes time chasing an encoding bug that is not there.
#
#   python tools\showlist.py

import json
import os
import sys
import urllib.request

API = "http://localhost:8091/api/user_list"

# From the environment, never a literal. This key authenticates card
# register/cancel/replace as well as user_list, so a copy pasted in here is a
# copy published. Get one from /api-keys.html and export DEMO_SERVER_API_KEY.
KEY = os.environ.get("DEMO_SERVER_API_KEY", "")

VN = {"male": "Nam", "female": "Nu", "": "-"}
ROLE = {"employee": "nhan vien", "contractor": "nha thau"}


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    if not KEY:
        print("DEMO_SERVER_API_KEY is not set. /api/user_list will answer 401.")
        print("Get a key from http://localhost:8091/api-keys.html")
        return 1
    request = urllib.request.Request(API, headers={"API-Key": KEY})
    with urllib.request.urlopen(request, timeout=10) as response:
        body = json.loads(response.read().decode("utf-8"))

    rows = sorted(body["data"], key=lambda r: r["card_uid"])
    print(f"{'HO VA TEN':<20} {'MA THE':<14} {'GIOI':<5} {'VAI TRO':<10} {'TU NGAY':<11} {'DEN NGAY':<11}")
    print("-" * 78)
    for r in rows:
        print(
            f"{r['username']:<20} {r['card_uid']:<14} "
            f"{VN.get(r['gender'], r['gender']):<5} {ROLE.get(r['role'], r['role']):<10} "
            f"{r['start_date'] or '-':<11} {r['expiry_date'] or '-':<11}"
        )
    print(f"\n{len(rows)} nguoi")
    return 0


if __name__ == "__main__":
    sys.exit(main())
