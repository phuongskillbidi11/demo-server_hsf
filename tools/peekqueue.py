# Peeks at hsf.card.issued without consuming anything.
#
#   python tools\peekqueue.py [count]
#
# ackmode reject_requeue_true puts every message back. ack_requeue_false would
# DELETE them -- never use that against a queue whose contents matter.

import base64
import json
import os
import sys
import urllib.request

MQ = "http://localhost:15672/api/queues/%2F/hsf.card.issued/get"

# From the environment, never a literal: a credential written here is a
# credential committed. Set RABBITMQ_USER / RABBITMQ_PASSWORD before running.
USER = os.environ.get("RABBITMQ_USER", "dev")
PASSWORD = os.environ.get("RABBITMQ_PASSWORD", "")
AUTH = base64.b64encode(f"{USER}:{PASSWORD}".encode()).decode()

VN = {"male": "Nam", "female": "Nu", "": "-"}


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    if not PASSWORD:
        print("RABBITMQ_PASSWORD is not set. The management API will answer 401.")
        return 1
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    payload = json.dumps(
        {"count": count, "ackmode": "reject_requeue_true", "encoding": "auto", "truncate": 50000}
    ).encode()
    request = urllib.request.Request(
        MQ,
        data=payload,
        headers={"Authorization": f"Basic {AUTH}", "Content-Type": "application/json"},
        method="POST",
    )
    with urllib.request.urlopen(request, timeout=15) as response:
        messages = json.loads(response.read().decode("utf-8"))

    print(f"{len(messages)} tin trong hang doi\n")
    print(f"{'ID':<4} {'HO VA TEN':<20} {'MA THE':<14} {'GIOI':<5} {'VAI TRO':<11} {'DEN NGAY':<11}")
    print("-" * 72)
    for message in messages:
        envelope = json.loads(message["payload"])
        p = envelope["payload"]
        print(
            f"{envelope['id']:<4} {p['username']:<20} {p['card_uid']:<14} "
            f"{VN.get(p['gender'], p['gender']):<5} {p['role']:<11} {p['expiry_date'] or '-':<11}"
        )

    if messages:
        print("\nphong bi day du cua tin dau tien:")
        print(json.dumps(json.loads(messages[0]["payload"]), ensure_ascii=False, indent=2))
        props = messages[0]["properties"]
        print(f"\ndelivery_mode={props.get('delivery_mode')}  content_type={props.get('content_type')}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
