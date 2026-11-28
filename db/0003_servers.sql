-- Servers added in the launcher's Servers panel. This computer's own server is
-- described by the `server_name` and `server_address` settings instead.
CREATE TABLE servers (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,
    name          VARCHAR NOT NULL,
    address       VARCHAR NOT NULL,
    generator     VARCHAR NOT NULL,
    prime         VARCHAR NOT NULL,
    server_public VARCHAR NOT NULL,
    created_at    DATETIME DEFAULT CURRENT_TIMESTAMP
);
