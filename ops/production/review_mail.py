"""One production review digest per batch. Never read tickets or previews."""
import json
import os
from pathlib import Path
import sqlite3
import sys
import time
from urllib.parse import quote
from urllib.error import HTTPError
from urllib.request import Request, urlopen


STATION = "https://blokaroka.com/admin"


def waiting(db):
    # The queue itself is the outbox. Withdrawn or already reviewed items
    # disappear automatically, even during a mail provider outage.
    builds = {row[0] for row in db.execute(
        "SELECT id FROM shipments WHERE state='pending'")}
    reports = {row[0] for row in db.execute("SELECT DISTINCT car FROM reports")}
    return builds, reports


def send(recipient, builds, reports, *, test=False):
    lines = ["This is a test of Blokaroka review alerts. No review is required."
             if test else "Blokaroka has new items for review."]
    if builds:
        lines.append(f"New submissions: {len(builds)}")
    if reports:
        lines.append(f"Newly reported cars: {len(reports)}")
    lines.append(f"Open the public review station: {STATION}")
    payload = {
        "_subject": ("[TEST] " if test else "") + "Blokaroka · Taskbar Express review",
        "_template": "table", "_captcha": "false", "_honey": "",
        "message": "\n".join(lines),
    }
    request = Request("https://formsubmit.co/ajax/" + quote(recipient, safe=""),
                      data=json.dumps(payload).encode(),
                      headers={"Content-Type": "application/json", "Accept": "application/json",
                               "User-Agent": "Blokaroka/1.3 (+https://blokaroka.com/)",
                               "Referer": STATION})
    try:
        with urlopen(request, timeout=60) as response:
            result = json.loads(response.read(16384))
    except HTTPError as error:
        # Avoid logging the provider URL, which includes the recipient.
        print(f"FormSubmit returned HTTP {error.code}.", file=sys.stderr)
        return False
    if not isinstance(result, dict):
        return False
    if "activation" in str(result.get("message", "")).lower():
        print("Check the review inbox for FormSubmit activation.", file=sys.stderr)
        return False
    return result.get("success") in (True, "true")


def check(db, path, recipient, now, deliver=send):
    state = json.loads(path.read_text()) if path.exists() else {}
    builds, reports = waiting(db)
    # Remember only open items. Repeated flags on an open car don't flood
    # the inbox. A later report after dismissal can notify the reviewer again.
    seen = set(state.get("builds", [])) & builds
    flagged = set(state.get("reports", [])) & reports
    retry = state.get("next", 0)

    def save(until):
        data = {"builds": sorted(seen), "reports": sorted(flagged), "next": until}
        tmp = path.with_suffix(".tmp")
        tmp.write_text(json.dumps(data))
        tmp.replace(path)

    if (builds == seen and reports == flagged) or now < retry:
        if len(seen) != len(state.get("builds", [])) or len(flagged) != len(state.get("reports", [])):
            save(retry)
        return

    # Allow at most one digest per five minutes. Back off before the network
    # call so a timeout, crash or activation request cannot cause a mail storm.
    save(now + 3600)
    try:
        accepted = deliver(recipient, builds - seen, reports - flagged)
    except (OSError, ValueError):
        accepted = False
    if not accepted:
        raise SystemExit("Review email unconfirmed. Check FormSubmit activation. Retrying in one hour.")
    seen, flagged = builds, reports
    save(now + 300)
    print("Review digest accepted for delivery.")


if __name__ == "__main__":
    # An explicit operator test never reads the queue or changes retry state.
    if sys.argv[1:] == ["--test"]:
        if not send(os.environ["REVIEW_EMAIL"], set(), set(), test=True):
            raise SystemExit("Test unconfirmed. Check for a FormSubmit activation email.")
        print("Review test accepted for delivery.")
        sys.exit(0)
    if len(sys.argv) != 1:
        raise SystemExit("Usage: review_mail.py [--test]")
    with sqlite3.connect("file:/var/lib/blokaroka/train.sqlite?mode=ro", uri=True) as db:
        check(db, Path("/var/lib/blokaroka-review/state.json"),
              os.environ["REVIEW_EMAIL"], int(time.time()))
