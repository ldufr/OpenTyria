# Quests

One file per quest named after its quest id: `{"format": 1, "quest": {...}}`.
`Mapper extract --out data` writes them from what the mapper recorded on every
map (see `docs/maps.md` and `code/mapper/MapperQuests.c`). OpenTyria doesn't
read them yet.

- `quest_add`, `general_info`, `name` and `description` are the fields of the
  first QUEST_ADD, QUEST_GENERAL_INFO, QUEST_UPDATE_NAME and QUEST_DESCRIPTION
  seen. Encoded strings are written as the game sends them.
- `markers` holds every different QUEST_ADD_MARKER and QUEST_UPDATE_MARKER.
- `givers` are the NPCs whose dialog choice (`dialog_id`) was followed by
  QUEST_ADD. `completions` are those whose choice was followed by QUEST_REMOVE
  with `reward`: the messages that came with it (gold, items, experience and
  skills).
