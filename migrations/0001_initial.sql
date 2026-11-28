CREATE TABLE decks (
    id INTEGER PRIMARY KEY AUTOINCREMENT CHECK (id BETWEEN 1 AND 9007199254740991),
    name TEXT NOT NULL CHECK (length(name) BETWEEN 1 AND 100 AND instr(name, char(0)) = 0),
    description TEXT NOT NULL DEFAULT '' CHECK (length(description) <= 1000 AND instr(description, char(0)) = 0),
    created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ', 'now')),
    updated_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ', 'now'))
) STRICT;

CREATE TABLE cards (
    id INTEGER PRIMARY KEY AUTOINCREMENT CHECK (id BETWEEN 1 AND 9007199254740991),
    deck_id INTEGER NOT NULL REFERENCES decks(id) ON DELETE CASCADE,
    question TEXT NOT NULL CHECK (length(question) BETWEEN 1 AND 2000 AND instr(question, char(0)) = 0),
    answer TEXT NOT NULL CHECK (length(answer) BETWEEN 1 AND 2000 AND instr(answer, char(0)) = 0),
    revision INTEGER NOT NULL DEFAULT 1 CHECK (revision BETWEEN 1 AND 9007199254740991),
    created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ', 'now')),
    updated_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ', 'now'))
) STRICT;

CREATE INDEX cards_by_deck ON cards(deck_id, id);

CREATE TABLE reviews (
    id INTEGER PRIMARY KEY AUTOINCREMENT CHECK (id BETWEEN 1 AND 9007199254740991),
    card_id INTEGER NOT NULL REFERENCES cards(id) ON DELETE CASCADE,
    request_id TEXT NOT NULL UNIQUE CHECK (
        length(request_id) = 36 AND length(replace(request_id, '-', '')) = 32
        AND substr(request_id, 9, 1) = '-' AND substr(request_id, 14, 1) = '-'
        AND substr(request_id, 19, 1) = '-' AND substr(request_id, 24, 1) = '-'
        AND request_id NOT GLOB '*[^0-9a-f-]*' AND instr(request_id, char(0)) = 0
    ),
    remembered INTEGER NOT NULL CHECK (remembered IN (0, 1)),
    reviewed_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ', 'now'))
) STRICT;

CREATE INDEX reviews_by_card ON reviews(card_id, id DESC);
