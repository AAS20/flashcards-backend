#!/usr/bin/env python3
"""Add the demonstration collection to a running Flashcards server."""
import argparse
import json
from urllib.request import Request, urlopen

DEMO = (
    ("Английский на каждый день", "Фразы для разговора и коротких поездок.", (
        ("Как по-английски «Не могли бы вы повторить?»", "Could you say that again, please?"),
        ("Как спросить, где находится ближайшая станция?", "Where is the nearest station?"),
        ("Что означает «I’m running late»?", "Я опаздываю."),
        ("Как пожелать хороших выходных?", "Have a nice weekend!"),
    )),
    ("Основы SQL", "Команды, ограничения и транзакции.", (
        ("Как выбрать только уникальные строки?", "Добавить DISTINCT после SELECT."),
        ("Какой оператор группирует строки?", "GROUP BY."),
        ("Для чего нужен внешний ключ?", "Он связывает строки разных таблиц и защищает ссылочную целостность."),
        ("Что гарантирует атомарность транзакции?", "Все её изменения фиксируются вместе или целиком откатываются."),
        ("Как отменить изменения текущей транзакции?", "Выполнить ROLLBACK."),
    )),
)


def request(server, path, payload=None):
    encoded = json.dumps(payload, ensure_ascii=False).encode("utf-8") if payload is not None else None
    headers = {"Content-Type": "application/json; charset=utf-8"} if encoded is not None else {}
    with urlopen(Request(server + path, data=encoded, headers=headers), timeout=5) as response:
        return json.load(response)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", nargs="?", default="http://127.0.0.1:8080")
    server = parser.parse_args().server.rstrip("/")
    decks = request(server, "/api/decks")
    for name, description, cards in DEMO:
        deck = next((deck for deck in decks if (deck["name"], deck["description"]) == (name, description)), None)
        if deck is None:
            deck = request(server, "/api/decks", {"name": name, "description": description})
        path = f"/api/decks/{deck['id']}/cards"
        existing = {(card["question"], card["answer"]) for card in request(server, path)}
        for question, answer in cards:
            if (question, answer) not in existing:
                request(server, path, {"question": question, "answer": answer})
        print(f"{name} (ID {deck['id']})")


if __name__ == "__main__":
    main()
