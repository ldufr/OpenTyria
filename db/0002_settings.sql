-- Application settings such as the Guild Wars data folder picked in the launcher.
CREATE TABLE settings (
    key        VARCHAR NOT NULL,
    value      VARCHAR NOT NULL,
    updated_at DATETIME DEFAULT CURRENT_TIMESTAMP,

    PRIMARY KEY (key)
);
