-- Every line the launcher and the servers log. "Clear log" in the launcher's
-- settings empties the table. `logged_at` is UTC like the time in the log line.
CREATE TABLE logs (
    id        INTEGER PRIMARY KEY AUTOINCREMENT,
    logged_at DATETIME NOT NULL,
    level     VARCHAR NOT NULL,
    message   VARCHAR NOT NULL
);
