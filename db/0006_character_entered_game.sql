-- 1 once the character has entered the game. The official servers place a
-- character at a different spawn point the first time it enters. Characters
-- created before this migration have already been in the game.
ALTER TABLE characters ADD COLUMN entered_game INTEGER NOT NULL DEFAULT 0;
UPDATE characters SET entered_game = 1;
