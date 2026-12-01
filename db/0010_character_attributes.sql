-- The attribute ranks of a character (see code/OpenTyria/GmLevel.c). An
-- attribute without a row has rank 0. The free attribute points come from the
-- level and the ranks so they aren't kept.
CREATE TABLE character_attributes (
    char_id    VARCHAR(36) NOT NULL,
    attribute  INTEGER NOT NULL,
    rank       INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (char_id, attribute)
);

CREATE TRIGGER characters_delete_attributes AFTER DELETE ON characters
BEGIN
    DELETE FROM character_attributes WHERE char_id = OLD.char_id;
END;
