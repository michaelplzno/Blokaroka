"""Exercise review notifications with a temporary queue and no network."""
import json
from pathlib import Path
import sqlite3
import sys
import tempfile
import unittest
from unittest.mock import patch
from io import BytesIO

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ops/production"))
import review_mail


class ReviewMail(unittest.TestCase):
    def test_delivery(self):
        with tempfile.TemporaryDirectory() as directory, sqlite3.connect(":memory:") as db:
            db.executescript("""
                CREATE TABLE shipments(id INTEGER, state TEXT);
                CREATE TABLE reports(car INTEGER);
                INSERT INTO shipments VALUES(1, 'approved'), (2, 'pending');
                INSERT INTO reports VALUES(9), (9);
            """)
            state = Path(directory) / "state.json"
            calls = []

            def run(now, success=True):
                def deliver(address, builds, reports):
                    calls.append((builds, reports))
                    return success
                review_mail.check(db, state, "test@example.org", now, deliver)

            with self.assertRaises(SystemExit):
                run(10, False)
            run(70)
            self.assertEqual(calls, [({2}, {9})])
            db.execute("DELETE FROM reports")
            run(3610)
            run(4000)
            self.assertEqual(calls, [({2}, {9}), ({2}, set())])
            db.executescript("""
                INSERT INTO reports VALUES(9);
                INSERT INTO shipments VALUES(3, 'withdrawn'), (4, 'pending');
            """)
            run(4010)
            self.assertEqual(calls[-1], ({4}, {9}))

    @patch.object(review_mail, 'urlopen')
    def test_counts_only(self, post):
        post.return_value = BytesIO(b'{"success":"true"}')
        self.assertTrue(review_mail.send("test@example.org", {123456}, {654321}))
        message = json.loads(post.call_args.args[0].data)["message"]
        self.assertIn("https://blokaroka.com/admin", message)
        self.assertNotIn("123456", message)
        self.assertNotIn("654321", message)
        post.return_value = BytesIO(b'{"success":false,"message":"activation required"}')
        self.assertFalse(review_mail.send("test@example.org", {1}, set()))
        post.return_value = BytesIO(b'{"success":true}')
        self.assertTrue(review_mail.send("test@example.org", set(), set(), test=True))
        test = json.loads(post.call_args.args[0].data)
        self.assertIn("[TEST]", test["_subject"])
        self.assertIn("No review is required", test["message"])


if __name__ == "__main__":
    unittest.main()
