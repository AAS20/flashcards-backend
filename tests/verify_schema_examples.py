"""Validate live request and response examples against the generated OpenAPI."""
import json
from pathlib import Path
import unittest
import uuid

from jsonschema import Draft202012Validator, FormatChecker

from http_test import ApiTest

document = json.loads((Path(__file__).resolve().parents[1] / "docs/site/openapi.yaml").read_text())
schemas = document["components"]["schemas"]


class SchemaExamples(ApiTest):
    def test_schema_examples(self):
        counts = 0

        def verify(schema, value):
            nonlocal counts
            Draft202012Validator(schemas[schema], format_checker=FormatChecker()).validate(value)
            counts += 1

        verify("Health", self.expect(200, "GET", "/health"))
        deck_input = {"name": "  " + "я" * 100 + "  ", "description": "😀"}
        verify("DeckInput", deck_input)
        deck = self.expect(201, "POST", "/api/decks", deck_input)
        verify("Deck", deck)
        assert deck["name"] == "я" * 100
        card_input = {"question": "Вопрос😀", "answer": "Строка 1\nСтрока 2"}
        verify("CardInput", card_input)
        deck_path = f"/api/decks/{deck['id']}"
        card = self.expect(201, "POST", deck_path + "/cards", card_input)
        verify("Card", card)
        review_input = {"request_id": str(uuid.uuid4()), "remembered": True, "revision": card["revision"]}
        verify("ReviewInput", review_input)
        review = self.expect(201, "POST", f"/api/cards/{card['id']}/reviews", review_input)
        verify("Review", review)
        verify("Statistics", self.expect(200, "GET", deck_path + "/statistics"))
        verify("Error", self.expect(400, "POST", "/api/decks", {"name": "   "}))
        print(f"Validated {counts} live input/output examples against generated schemas.")


if __name__ == "__main__":
    unittest.main(defaultTest="SchemaExamples.test_schema_examples")
