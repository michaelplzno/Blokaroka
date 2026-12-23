"""Snapshot the live WAL database, then restore and check a disposable copy."""
from contextlib import closing
from datetime import datetime, timezone
from pathlib import Path
import sqlite3
import tempfile

import os

service = os.environ.get("TRAIN_SERVICE", "blokaroka-staging")
if service not in ("blokaroka", "blokaroka-staging"):
    raise ValueError("Unknown train service")
source = Path("/var/lib") / service / "train.sqlite"
folder = Path("/var/backups") / service
folder.mkdir(mode=0o700, exist_ok=True)
stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")
snapshot = folder / f"train-{stamp}.sqlite"


def contents(db):
    if db.execute("PRAGMA integrity_check").fetchall() != [("ok",)]:
        raise RuntimeError("SQLite integrity check failed")
    # Old snapshots predate the review queue. Check every table present,
    # including the sequence that keeps removed car numbers retired.
    tables = {row[0] for row in db.execute("SELECT name FROM sqlite_master WHERE type='table'")}
    return {name: db.execute(f"SELECT * FROM {name} ORDER BY rowid").fetchall()
            for name in ("cars", "shipments", "reports", "sqlite_sequence") if name in tables}


with tempfile.TemporaryDirectory(dir=folder) as scratch:
    candidate = Path(scratch) / "snapshot.sqlite"
    with closing(sqlite3.connect(f"file:{source}?mode=ro", uri=True)) as live, \
            closing(sqlite3.connect(candidate)) as backup, \
            closing(sqlite3.connect(Path(scratch) / "restore.sqlite")) as restored:
        live.backup(backup)
        backup.execute("PRAGMA journal_mode=DELETE")
        backup.backup(restored)
        rows = contents(backup)
        if contents(restored) != rows:
            raise RuntimeError("Restored cars do not match the snapshot")
    candidate.rename(snapshot)

print(f"Verified restore of {len(rows['cars'])} cars and {len(rows)} tables from {snapshot}")
# Keep the latest 30 verified snapshots, including pre-release backups.
for old in sorted(folder.glob("train-*.sqlite"))[:-30]:
    old.unlink()
