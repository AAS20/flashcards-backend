"""Drive generated transport boundaries through the real HTTP app and a disposable database."""
import json
from pathlib import Path
import sys
import unittest
from urllib.parse import urlencode

BINARY, MIGRATIONS, SCHEMA = sys.argv[1:4]
REPORT = Path(sys.argv[4]) if len(sys.argv) == 5 else None
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools/testing"))
from boundaries import boundaries, enum_cases, explicit_parser_cases, inventory, verify

sys.argv = [sys.argv[0], BINARY, MIGRATIONS]
import http_test

SEEDS = {
    "DeckInput": {"name": "Generated deck", "description": "  literal spaces  "},
    "CardInput": {"question": "Generated question", "answer": "Generated answer"},
    "ReviewInput": {"request_id": "bd5439e4-f288-43f9-abbe-71eb0cb82eb0", "remembered": True, "revision": 1},
}


class Generated(http_test.ApiTest):
    # Keep the existing hand-authored suite separate: only load these new methods below.
    def test_generated_boundary_cases(self):
        spec = json.loads(Path(SCHEMA).read_bytes())
        components = spec["components"]["schemas"]
        self.assertEqual(components["DeckInput"]["properties"]["name"]["x-normalizedMaxLength"], 100)
        self.assertEqual(components["CardInput"]["properties"]["question"]["x-normalizedMaxLength"], 2000)
        self.assertEqual(components["ReviewInput"]["properties"]["revision"]["minimum"], 1)

        def generate():
            all_cases = [case for component, seed in SEEDS.items() for case in
                         boundaries(component, components[component], seed, 201,
                                    positive_text=component != "ReviewInput",
                                    expected_defaults={"description": ""} if component == "DeckInput" else {})]
            mode = spec["paths"]["/api/decks/{id}/study"]["get"]["parameters"][0]["schema"]
            return inventory([*all_cases, *enum_cases("StudyQuery", "mode", mode, ["all", "unlearned"]),
                              *explicit_parser_cases()])

        cases, encoded, digest = generate()
        repeated = generate()
        self.assertEqual(encoded, repeated[1])
        self.assertEqual(digest, repeated[2])
        if REPORT is not None:
            REPORT.parent.mkdir(parents=True, exist_ok=True)
            data = encoded.encode()
            if not REPORT.exists() or REPORT.read_bytes() != data:
                pending = REPORT.with_suffix(".tmp")
                pending.write_bytes(data)
                pending.replace(REPORT)
        deck = self.expect(201, "POST", "/api/decks", {"name": "Independent fixture deck"})
        cards = f"/api/decks/{deck['id']}/cards"
        fixture = self.expect(201, "POST", cards, {"question": "Independent fixture", "answer": "ok"})
        reviews = f"/api/cards/{fixture['id']}/reviews"
        endpoint = {"DeckInput": "/api/decks", "CardInput": cards, "ReviewInput": reviews}

        for case in cases:
            with self.subTest(case=case.id):
                if case.component == "StudyQuery":
                    status, _, body = self.request("GET", f"/api/decks/{deck['id']}/study?{urlencode(case.payload)}")
                elif case.raw_hex:
                    status, _, body = self.request("POST", endpoint[case.component], raw=bytes.fromhex(case.raw_hex),
                                                   headers={"Content-Type": "application/json"})
                else:
                    status, _, body = self.request("POST", endpoint[case.component], case.payload)
                verify(case, status, body)

        # Prove that the oracle catches a false transport success and a bad normalization result.
        negative = next(case for case in cases if case.expected_status == 400)
        with self.assertRaises(AssertionError):
            verify(negative, 201, {})
        with self.assertRaises(ValueError):
            inventory([negative, negative])
        with self.assertRaisesRegex(ValueError, "exceeds its 1-case cap"):
            list(boundaries("DeckInput", components["DeckInput"], SEEDS["DeckInput"], 201, expected_defaults={"description": ""}, cap=1))
        normalized = next(case for case in cases if case.result_field)
        with self.assertRaises(AssertionError):
            verify(normalized, 201, {normalized.result_field: "intentionally wrong"})
        print(f"{len(cases)} generated boundary cases; deterministic inventory SHA-256 {digest}")

    def test_independent_composition_cases(self):
        payload = b"bad JSON"
        self.assertIn("id", self.expect(400, "PUT", "/api/decks/0", raw=payload,
                                         headers={"Content-Type": "text/plain"})["fields"])
        self.expect(400, "POST", "/api/decks", {"unexpected": True})
        self.assertIn("name", self.expect(400, "PUT", "/api/decks/999",
                                          {"name": "   "})["fields"])


if __name__ == "__main__":
    suite = unittest.TestSuite(Generated(name) for name in (
        "test_generated_boundary_cases", "test_independent_composition_cases"
    ))
    raise SystemExit(not unittest.TextTestRunner().run(suite).wasSuccessful())
