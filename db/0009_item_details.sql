-- What CREATE_NAMED_ITEM sends that the items didn't keep: an item picked up
-- on the ground (the weapon of the chest of 490 for example) keeps its name
-- and its modifiers. `name` is the encoded string as UTF-16 code units and
-- `modifiers` the 32-bit modifiers, both little-endian.
ALTER TABLE items ADD COLUMN materials INTEGER NOT NULL DEFAULT 0;
ALTER TABLE items ADD COLUMN value INTEGER NOT NULL DEFAULT 0;
ALTER TABLE items ADD COLUMN unk1 INTEGER NOT NULL DEFAULT 0;
ALTER TABLE items ADD COLUMN name BLOB;
ALTER TABLE items ADD COLUMN modifiers BLOB;
