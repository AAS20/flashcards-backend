"""Run the REST contract against a real Drogon server and isolated SQLite."""
import http.client
import json
import os
from pathlib import Path
import socket
import sqlite3
import subprocess
import sys
import tempfile
import time
import unittest
import uuid

BINARY = Path(sys.argv.pop(1)).resolve()
MIGRATIONS = Path(sys.argv.pop(1)).resolve()
LOCAL_ORIGIN = "http://localhost:5173"


class ApiTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="flashcards-http-")
        self.addCleanup(temp.cleanup)
        self.db = Path(temp.name) / "test.db"
        (Path(temp.name) / "local.html").write_text("Local file", encoding="utf-8")
        with socket.socket() as reservation:
            reservation.bind(("127.0.0.1", 0))
            self.port = reservation.getsockname()[1]
        self.server_log = Path(temp.name) / "server.log"
        log = open(self.server_log, "w+b")
        self.addCleanup(log.close)
        self.server = subprocess.Popen(
            [str(BINARY)],
            cwd=temp.name,
            stdout=log,
            stderr=subprocess.STDOUT,
            env={
                **os.environ,
                "FLASHCARDS_DB": str(self.db),
                "FLASHCARDS_MIGRATIONS": str(MIGRATIONS),
                "FLASHCARDS_PORT": str(self.port),
                "FLASHCARDS_HOST": "127.0.0.1",
                "FLASHCARDS_CORS_ORIGINS": LOCAL_ORIGIN,
                "FLASHCARDS_TLS_CERT": "",
                "FLASHCARDS_TLS_KEY": "",
            },
        )
        self.addCleanup(self.stop_server, log)
        deadline = time.monotonic() + 10
        while self.server.poll() is None and time.monotonic() < deadline:
            try:
                if self.request("GET", "/health")[0] == 200:
                    return
            except OSError:
                time.sleep(0.05)
        self.fail("Server did not become healthy")

    def stop_server(self, log):
        self.server.terminate()
        try:
            self.server.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.server.kill()
            self.server.wait()
        result = self._outcome.result
        if any(test is self for test, _ in result.failures + result.errors):
            log.seek(0)
            print(log.read().decode("utf-8", errors="replace"), file=sys.stderr)

    def request(self, method, path, payload=None, *, raw=None, headers=None):
        headers = dict(headers or {})
        if payload is not None:
            raw = json.dumps(payload, ensure_ascii=False).encode()
            headers.setdefault("Content-Type", "application/json; charset=utf-8")
        client = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        try:
            client.request(method, path, body=raw, headers=headers)
            response = client.getresponse()
            data = response.read()
            return response.status, response.headers, (
                json.loads(data) if data and response.headers.get_content_type() == "application/json" else data
            )
        finally:
            client.close()

    def expect(self, status, method, path, payload=None, **kwargs):
        actual, headers, data = self.request(method, path, payload, **kwargs)
        self.assertEqual(actual, status, (method, path, data))
        self.assertTrue(headers.get("X-Request-ID") or status == 413)
        if status not in (204, 413):
            self.assertEqual(headers.get_content_type(), "application/json")
        return data

    def test_crud_study_review_and_statistics(self):
        self.assertEqual(self.expect(200, "GET", "/health"), {"status": "ok"})
        self.assertEqual(self.expect(200, "GET", "/api/decks"), [])
        deck = self.expect(201, "POST", "/api/decks", {"name": "  Биология  "})
        self.assertEqual(deck["name"], "Биология")
        self.assertEqual(deck["description"], "")
        path = f"/api/decks/{deck['id']}"
        changed = self.expect(200, "PUT", path, {"name": "География", "description": "  Раздел 1  "})
        self.assertEqual(changed["description"], "  Раздел 1  ")
        self.assertEqual(changed["created_at"], deck["created_at"])
        self.assertEqual(self.expect(200, "GET", path), changed)
        self.assertEqual(self.expect(200, "GET", path + "/cards"), [])
        self.assertEqual(self.expect(200, "GET", path + "/study?mode=unlearned"), [])
        self.assertEqual(self.expect(200, "GET", path + "/statistics"),
                         dict.fromkeys(["total", "new_count", "remembered_count", "forgotten_count", "review_count"], 0))

        cards = [
            self.expect(201, "POST", path + "/cards", {"question": f"Вопрос {number}", "answer": "Раз\nДва"})
            for number in range(3)
        ]
        self.assertEqual(self.expect(200, "GET", path + "/cards"), cards)
        self.assertEqual(self.expect(200, "GET", path + "/study?mode=all"), cards)
        first = f"/api/cards/{cards[0]['id']}"
        self.assertEqual(self.expect(200, "GET", first), cards[0])

        requests = []
        for card, remembered in zip(cards, [True, True, False], strict=True):
            review_path = f"/api/cards/{card['id']}/reviews"
            rating = {"request_id": str(uuid.uuid4()), "revision": card["revision"], "remembered": remembered}
            requests.append(rating)
            review = self.expect(201, "POST", review_path, rating)
            self.assertEqual(self.expect(200, "POST", review_path, rating), review)
        self.assertEqual(self.expect(409, "POST", first + "/reviews", {**requests[0], "remembered": False})["code"],
                         "request_conflict")
        self.assertEqual(self.expect(200, "GET", path + "/study?mode=unlearned"), [cards[2]])
        self.assertEqual(self.expect(200, "GET", path + "/statistics"), {
            "total": 3, "new_count": 0, "remembered_count": 2, "forgotten_count": 1, "review_count": 3,
        })
        third = f"/api/cards/{cards[2]['id']}"
        self.expect(201, "POST", third + "/reviews", {**requests[2], "request_id": str(uuid.uuid4()), "remembered": True})
        self.assertEqual(self.expect(200, "GET", path + "/study?mode=unlearned"), [])
        unchanged = self.expect(200, "PUT", first, {"question": "  Вопрос 0 ", "answer": "Раз\nДва"})
        self.assertEqual(unchanged, cards[0])
        revised = self.expect(200, "PUT", first, {"question": "Новая редакция", "answer": "Ответ"})
        self.assertEqual(revised["revision"], 2)
        self.assertEqual(self.expect(409, "POST", first + "/reviews", requests[0])["code"], "stale_revision")
        self.assertEqual(self.expect(200, "GET", path + "/study?mode=unlearned"), [revised])
        self.assertEqual(self.expect(204, "DELETE", third), b"")
        self.assertEqual(self.expect(404, "POST", third + "/reviews", requests[2])["code"], "not_found")
        self.assertEqual(self.expect(200, "GET", path + "/statistics"), {
            "total": 2, "new_count": 1, "remembered_count": 1, "forgotten_count": 0, "review_count": 1,
        })
        self.expect(204, "DELETE", path)
        self.expect(404, "GET", first)
        self.assertEqual(self.expect(200, "GET", "/api/decks"), [])
        with sqlite3.connect(self.db) as db:
            self.assertEqual(db.execute("SELECT count(*) FROM reviews").fetchone(), (0,))

    def test_validation_and_transport(self):
        for path in ["/api/decks/0", "/api/decks/-2", "/api/decks/x", "/api/decks/9007199254740992"]:
            self.expect(400, "GET", path)
        self.expect(404, "GET", "/api/unknown")
        self.expect(404, "GET", "/local.html")
        self.expect(404, "GET", "/api/cards/42")
        self.expect(404, "POST", "/api/decks/42/cards", {"question": "Q", "answer": "A"})
        self.expect(405, "PATCH", "/api/decks")
        self.expect(415, "POST", "/api/decks", raw=b"{}")
        for body in [b"bad", b"{}", b'{"name":"one","name":"two"}', b'{"name":"\xff"}', b"[]", b'{"name":"a"} junk']:
            self.expect(400, "POST", "/api/decks", raw=body, headers={"Content-Type": "application/json"})
        self.expect(400, "POST", "/api/decks", {"name": " "})
        self.expect(400, "POST", "/api/decks", {"name": "Ж" * 101})
        self.expect(400, "POST", "/api/decks", {"name": "valid", "description": None})
        self.expect(413, "POST", "/api/decks", raw=b"x" * (64 * 1024 + 1),
                    headers={"Content-Type": "application/json"})
        self.assertEqual(self.expect(200, "GET", "/api/decks"), [])
        deck_id = self.expect(201, "POST", "/api/decks", {"name": "Ж" * 100})["id"]
        self.expect(400, "GET", f"/api/decks/{deck_id}/study?mode=unsupported")
        self.expect(400, "GET", f"/api/decks/{deck_id}/study")
        self.expect(400, "POST", f"/api/decks/{deck_id}/cards", {"question": "Q" * 2001, "answer": "A"})
        card_id = self.expect(201, "POST", f"/api/decks/{deck_id}/cards", {"question": "Q", "answer": "A"})["id"]
        path = f"/api/cards/{card_id}/reviews"
        valid = {"request_id": str(uuid.uuid4()), "revision": 1, "remembered": False}
        for invalid in [{"remembered": 0}, {"remembered": "false"}, {"revision": 1.0}, {"revision": 0},
                        {"revision": 9007199254740992}, {"request_id": "invalid"}]:
            self.expect(400, "POST", path, {**valid, **invalid})
        self.expect(201, "POST", path, valid)

    def test_json_contract_shapes_and_defaults(self):
        def shape(value, fields):
            self.assertEqual(set(value), set(fields))
            for key, wanted in fields.items():
                self.assertIs(type(value[key]), wanted, key)
            for key in set(fields) & {"created_at", "updated_at", "reviewed_at"}:
                self.assertRegex(value[key], r"^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z$")

        deck_fields = dict(id=int, name=str, description=str, created_at=str, updated_at=str)
        card_fields = dict(id=int, deck_id=int, question=str, answer=str, revision=int, created_at=str, updated_at=str)
        review_fields = dict(id=int, card_id=int, request_id=str, remembered=bool, reviewed_at=str)
        statistic_fields = dict.fromkeys(["total", "new_count", "remembered_count", "forgotten_count", "review_count"], int)

        missing = self.expect(400, "POST", "/api/decks", {"description": None})
        self.assertEqual(missing, {"code": "invalid_input", "message": "Некорректные данные",
                                   "fields": {"name": "Обязательное поле", "description": "Недопустимый тип значения"}})
        self.assertEqual(self.expect(400, "POST", "/api/decks", {"extra": True}),
                         {"code": "invalid_input", "message": "Некорректные данные"})
        self.assertEqual(self.expect(200, "GET", "/health"), {"status": "ok"})
        deck = self.expect(201, "POST", "/api/decks", {"name": " " * 10 + "Я" * 100 + " " * 10})
        shape(deck, deck_fields)
        self.assertEqual((deck["name"], deck["description"]), ("Я" * 100, ""))
        deck_url = f"/api/decks/{deck['id']}"
        self.assertEqual(self.expect(200, "GET", "/api/decks"), [deck])
        self.assertEqual(self.expect(200, "GET", deck_url), deck)
        shape(self.expect(200, "PUT", deck_url, {"name": "Name", "description": "Detail"}), deck_fields)
        self.assertEqual(self.expect(200, "PUT", deck_url, {"name": "Name"})["description"], "")

        card = self.expect(201, "POST", deck_url + "/cards", {"question": "Q", "answer": "A"})
        shape(card, card_fields)
        self.assertEqual(self.expect(200, "GET", deck_url + "/cards"), [card])
        self.assertEqual(self.expect(200, "GET", deck_url + "/study?mode=all"), [card])
        card_url = f"/api/cards/{card['id']}"
        self.assertEqual(self.expect(200, "GET", card_url), card)
        card = self.expect(200, "PUT", card_url, {"question": "Q2", "answer": "A"})
        shape(card, card_fields)
        self.assertEqual(card["revision"], 2)

        request_id = str(uuid.uuid4()).upper()
        input_review = {"request_id": request_id, "revision": card["revision"], "remembered": True}
        review_url = card_url + "/reviews"
        review = self.expect(201, "POST", review_url, input_review)
        shape(review, review_fields)
        self.assertEqual(review["request_id"], request_id.lower())
        self.assertEqual(self.expect(200, "POST", review_url, input_review), review)
        self.assertEqual(self.expect(200, "GET", deck_url + "/study?mode=unlearned"), [])
        shape(self.expect(200, "GET", deck_url + "/statistics"), statistic_fields)
        self.assertEqual(self.expect(204, "DELETE", card_url), b"")
        self.assertEqual(self.expect(204, "DELETE", deck_url), b"")
        self.assertEqual(set(self.expect(404, "GET", card_url)), {"code", "message"})

    def test_reflected_route_binding_parity(self):
        deck = self.expect(201, "POST", "/api/decks", {"name": "  Boundaries 🦊  ", "description": "  keep spaces  "})
        self.assertEqual(deck["name"], "Boundaries 🦊")
        self.assertEqual(deck["description"], "  keep spaces  ")
        deck_id = deck["id"]
        path = f"/api/decks/{deck_id}"
        json_header = {"Content-Type": "application/json"}
        for token in ("0", "-1", "letters", "9007199254740992", "999999999999999999999999"):
            rejected = self.expect(400, "GET", "/api/decks/" + token)
            self.assertIn("id", rejected["fields"])
        self.assertEqual(self.expect(200, "GET", f"/api/decks/00{deck_id}"), deck)

        bad_path = self.expect(400, "PUT", "/api/decks/0", raw=b"not json", headers={"Content-Type": "text/plain"})
        self.assertIn("id", bad_path["fields"])
        self.expect(415, "PUT", path, raw=b"not json", headers={"Content-Type": "text/plain"})
        for raw in (b"{", b'{"name":"a","name":"b"}', b'{"name":"a"} true', b'["a"]', b"null",
                    b'{"name":"\\u0000"}', b'{"name":"\xff"}'):
            self.expect(400, "POST", "/api/decks", raw=raw, headers=json_header)
        self.expect(400, "POST", "/api/decks", {"name": "🦊" * 101})
        self.assertEqual(self.expect(200, "GET", "/api/decks"), [deck])

        study = path + "/study"
        for query in ("", "?mode=", "?mode=absent"):
            response = self.expect(400, "GET", study + query)
            self.assertIn("mode", response["fields"])
        self.assertEqual(self.expect(200, "GET", study + "?mode=%61ll"), [])
        for query in ("?mode=all&mode=unlearned", "?mode=unlearned&mode=unsupported",
                      "?mode=unsupported&mode=all", "?mode=%2561ll"):
            self.request("GET", study + query)  # Compare exact legacy Drogon parameter selection.

        status, headers, body = self.request("HEAD", path)
        self.assertEqual(status, 405)
        self.assertEqual(body, b"")
        self.assertEqual(headers["Allow"], "GET, PUT, DELETE, OPTIONS")
        self.expect(405, "PATCH", path)
        self.expect(404, "GET", "/api/route-that-is-not-registered")
        self.request("GET", path + "/")
        self.request("GET", path.replace("/decks/", "/DECKS/"))
        self.request("GET", path.replace("/decks/", "/%64ecks/"))

        preflight = {"Origin": LOCAL_ORIGIN, "Access-Control-Request-Method": "PUT",
                     "Access-Control-Request-Headers": "Content-Type",
                     "Access-Control-Request-Private-Network": "true"}
        actual, headers, body = self.request("OPTIONS", path, headers=preflight)
        self.assertEqual((actual, body), (204, b""))
        self.assertEqual(headers["Access-Control-Allow-Private-Network"], "true")
        self.assertEqual(headers["Access-Control-Allow-Methods"], "GET, PUT, DELETE, OPTIONS")
        self.expect(403, "OPTIONS", path, headers={**preflight, "Access-Control-Request-Headers": "X-Not-Allowed"})
        self.expect(405, "OPTIONS", path, headers={**preflight, "Access-Control-Request-Method": "PATCH"})
        status, response_headers, _ = self.request("GET", "/health", headers={
            "Authorization": "Bearer synthetic-not-a-credential", "Cookie": "example=synthetic-cookie"
        })
        self.assertEqual(status, 200)
        request_id = response_headers["X-Request-ID"]
        matched = []
        deadline = time.monotonic() + 2
        while not matched and time.monotonic() < deadline:
            text = self.server_log.read_text(encoding="utf-8", errors="replace")
            matched = [json.loads(line) for line in text.splitlines()
                       if line.startswith("{") and request_id in line]
            if not matched:
                time.sleep(0.01)
        self.assertEqual(len(matched), 1)
        self.assertEqual(matched[0]["request_id"], request_id)
        self.assertEqual(matched[0]["path"], "/health")
        self.assertEqual(matched[0]["method"], "GET")
        self.assertEqual(matched[0]["status"], 200)
        self.assertNotIn("synthetic-not-a-credential", text)
        self.assertNotIn("synthetic-cookie", text)
        self.expect(204, "DELETE", path)
        self.assertEqual(self.expect(200, "GET", "/api/decks"), [])

    def test_cors_and_database_outage(self):
        preflight = {
            "Origin": LOCAL_ORIGIN, "Access-Control-Request-Method": "POST",
            "Access-Control-Request-Headers": "content-type",
            "Access-Control-Request-Private-Network": "true",
        }
        status, headers, body = self.request("OPTIONS", "/api/decks", headers=preflight)
        self.assertEqual(status, 204)
        self.assertEqual(body, b"")
        self.assertEqual(headers.get("Access-Control-Allow-Origin"), LOCAL_ORIGIN)
        self.assertIn("POST", headers.get("Access-Control-Allow-Methods"))
        self.assertEqual(headers.get("Access-Control-Allow-Headers"), "Content-Type")
        self.assertEqual(headers.get("Access-Control-Allow-Private-Network"), "true")
        self.assertIn("Origin", headers.get("Vary"))
        status, headers, _ = self.request("OPTIONS", "/api/decks", headers={**preflight, "Origin": "https://other.test"})
        self.assertEqual(status, 403)
        self.assertIsNone(headers.get("Access-Control-Allow-Origin"))

        with sqlite3.connect(self.db, isolation_level=None) as lock:
            lock.execute("BEGIN EXCLUSIVE")
            try:
                status, headers, body = self.request("GET", "/health", headers={"Origin": LOCAL_ORIGIN})
                self.assertEqual(status, 503)
                self.assertEqual(body["code"], "unavailable")
                self.assertEqual(headers.get("Access-Control-Allow-Origin"), LOCAL_ORIGIN)
                self.assertEqual(self.expect(503, "GET", "/api/decks")["code"], "unavailable")
            finally:
                lock.rollback()
        self.expect(200, "GET", "/health")


if __name__ == "__main__":
    unittest.main()
