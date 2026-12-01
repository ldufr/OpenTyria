-- The beta toggles picked on the last step of character creation. The client
-- sends them in CHAR_CREATION_CONFIRM. See CharModeFlags in GmChar.h: 1 is
-- Reforged Mode, 2 is Dhuum's Covenant and 4 is Melandru's Accord.
ALTER TABLE characters ADD COLUMN mode_flags INTEGER NOT NULL DEFAULT 0;
