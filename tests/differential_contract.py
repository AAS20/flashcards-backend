"""Compare the HTTP contract and SQLite state of two Flashcards executables."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime
import hashlib
import importlib.util
import itertools
import json
from pathlib import Path
import sqlite3
import sys
import threading
import types
import unittest
import uuid

TIMESTAMPS = {"created_at", "updated_at", "reviewed_at"}
VOLATILE_HEADERS = {"date", "x-request-id"}


def normalize(data):
    if isinstance(data, dict):
        return {
            key: checked_timestamp(value) if key in TIMESTAMPS else normalize(value)
            for key, value in data.items()
        }
    if isinstance(data, list):
        return [normalize(value) for value in data]
    if isinstance(data, bytes):
        return {"bytes_hex": data.hex()}
    return data


def checked_timestamp(value):
    parsed = datetime.fromisoformat(value)
    if not value.endswith("Z") or parsed.utcoffset().total_seconds() != 0:
        raise AssertionError(f"Expected UTC timestamp with Z suffix, got {value!r}")
    return "<utc>"


def contract_module(binary, migrations):
    spec = importlib.util.spec_from_file_location("_http_contract", Path(__file__).with_name("http_test.py"))
    module = importlib.util.module_from_spec(spec)
    argv = sys.argv
    try:
        # Keep the existing HTTP suite's standalone CLI unchanged.
        sys.argv = [str(spec.origin), str(binary), str(migrations)]
        spec.loader.exec_module(module)
    finally:
        sys.argv = argv
    counter = itertools.count(1)
    module.uuid = types.SimpleNamespace(uuid4=lambda: uuid.UUID(int=next(counter), version=4))
    return module


def run(binary, migrations):
    module = contract_module(binary, migrations)
    transcript = []

    class RecordingContract(module.ApiTest):
        def setUp(self):
            self.recording = False
            super().setUp()
            self.recording = True

        def request(self, method, path, payload=None, *, raw=None, headers=None):
            code, received, body = super().request(method, path, payload, raw=raw, headers=headers)
            if self.recording:
                self.record_exchange(method, path, payload, raw, headers, code, received, body)
            return code, received, body

        def record_exchange(self, method, path, payload, raw, headers, code, received, body):
            request_id = received.get("X-Request-ID")
            if request_id is not None:
                uuid.UUID(request_id)
            transcript.append({
                "scenario": self._testMethodName,
                "request": {
                    "method": method, "path": path, "payload": payload, "headers": headers,
                    "raw_sha256": hashlib.sha256(raw).hexdigest() if isinstance(raw, bytes) else raw,
                },
                "status": code,
                "has_request_id": request_id is not None,
                "headers": sorted((key.lower(), val) for key, val in received.items()
                                  if key.lower() not in VOLATILE_HEADERS),
                "body": normalize(body),
            })

        def test_concurrent_review_and_recovery(self):
            deck = self.expect(201, "POST", "/api/decks", {"name": "Parallel review"})
            deck_path = f"/api/decks/{deck['id']}"
            card = self.expect(201, "POST", deck_path + "/cards", {"question": "Q", "answer": "A"})
            path = f"/api/cards/{card['id']}/reviews"
            rating = {"request_id": "2cebb306-859b-4b9e-88fb-b6a4da3af917",
                      "remembered": True, "revision": card["revision"]}
            gate = threading.Barrier(2)
            unrecorded = super().request

            def concurrent(_):
                gate.wait(timeout=3)
                return unrecorded("POST", path, rating)

            with ThreadPoolExecutor(max_workers=2) as pool:
                outcomes = sorted(pool.map(concurrent, range(2)), key=lambda response: response[0])
            self.assertEqual([response[0] for response in outcomes], [200, 201])
            self.assertEqual(outcomes[0][2], outcomes[1][2])
            for code, headers, body in outcomes:
                self.record_exchange("POST", path, rating, None, None, code, headers, body)
            # Ignore the response in the business client; its later identical retry must still be a replay.
            self.request("POST", path, rating)
            replay = self.expect(200, "POST", path, {**rating, "request_id": rating["request_id"].upper()})
            self.assertEqual(replay, outcomes[0][2])
            self.assertEqual(self.expect(409, "POST", path, {**rating, "remembered": False})["code"],
                             "request_conflict")
            for malformed in ({**rating, "revision": 1.5}, {**rating, "remembered": "true"},
                              {key: value for key, value in rating.items() if key != "remembered"}):
                self.expect(400, "POST", path, malformed)
            stats = self.expect(200, "GET", deck_path + "/statistics")
            self.assertEqual((stats["total"], stats["review_count"], stats["remembered_count"]), (1, 1, 1))

        def tearDown(self):
            with sqlite3.connect(self.db) as database:
                database.row_factory = sqlite3.Row
                integrity = database.execute("PRAGMA foreign_key_check").fetchall()
                self.assertEqual(integrity, [])
                self.assertEqual(database.execute("PRAGMA integrity_check").fetchone()[0], "ok")
                for table in ("decks", "cards"):
                    for created, updated in database.execute(f"SELECT created_at, updated_at FROM {table}"):
                        self.assertLessEqual(datetime.fromisoformat(created), datetime.fromisoformat(updated))
                transcript.append({
                    "scenario": self._testMethodName,
                    "schema": [tuple(row) for row in database.execute(
                        "SELECT type, name, tbl_name, sql FROM sqlite_schema ORDER BY type, name")],
                    "schema_version": database.execute("PRAGMA user_version").fetchone()[0],
                    "tables": {
                        name: [normalize(dict(row)) for row in database.execute(statement)]
                        for name, statement in (
                            ("decks", "SELECT * FROM decks ORDER BY id"),
                            ("cards", "SELECT * FROM cards ORDER BY id"),
                            ("reviews", "SELECT * FROM reviews ORDER BY id"),
                        )
                    },
                })

    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(RecordingContract))
    if not result.wasSuccessful():
        raise SystemExit(f"HTTP assertions failed for {binary.name}")
    return transcript


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("baseline_migrations", type=Path)
    parser.add_argument("candidate_migrations", type=Path)
    parser.add_argument("--evidence", type=Path)
    args = parser.parse_args()
    baseline = run(args.baseline, args.baseline_migrations)
    candidate = run(args.candidate, args.candidate_migrations)
    if args.evidence:
        args.evidence.mkdir(parents=True, exist_ok=True)
        for label, records in (("baseline", baseline), ("candidate", candidate)):
            (args.evidence / f"{label}.json").write_text(json.dumps(records, ensure_ascii=False, indent=2) + "\n")
    for number, (before, after) in enumerate(itertools.zip_longest(baseline, candidate), 1):
        if before != after:
            raise SystemExit("Contract mismatch at record " + str(number) + ":\n" + json.dumps(
                {"baseline": before, "candidate": after}, ensure_ascii=False, indent=2))
    print(f"Identical contract: {len(baseline)} HTTP/SQLite records.")


if __name__ == "__main__":
    main()
