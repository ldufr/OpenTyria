-- The quest log of a character and the mission objectives it has on each map
-- (see code/OpenTyria/GmStory.h). `map_id` of a quest is the map whose
-- manifest has the quest. A quest that's done stays with `completed` 1.
CREATE TABLE character_quests (
    char_id    VARCHAR(36) NOT NULL,
    quest_id   INTEGER NOT NULL,
    map_id     INTEGER NOT NULL,
    stage      INTEGER NOT NULL DEFAULT 0,
    completed  INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (char_id, quest_id)
);

-- The objectives are sent again in the order they were added (rowid).
CREATE TABLE character_objectives (
    char_id      VARCHAR(36) NOT NULL,
    map_id       INTEGER NOT NULL,
    objective_id INTEGER NOT NULL,
    completed    INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (char_id, map_id, objective_id)
);

CREATE TRIGGER characters_delete_story AFTER DELETE ON characters
BEGIN
    DELETE FROM character_quests WHERE char_id = OLD.char_id;
    DELETE FROM character_objectives WHERE char_id = OLD.char_id;
END;
