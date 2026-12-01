# Mobs

One file per NPC type named after its NPC id. `Mapper extract --out data`
writes them from what the mapper recorded on every map (see `docs/maps.md` and
`code/mapper/MapperMobs.c`). OpenTyria doesn't read them yet.

- `npc_update_properties` and `model_files` are the fields of its
  NPC_UPDATE_PROPERTIES (with its level and profession) and NPC_UPDATE_MODEL.
- `maps` are the maps it was seen on with how many agents and `teams` their team
  tokens.
- `skills`, `combat` and `properties` count the skill messages, the
  AGENT_PROPERTY_UPDATE_*_TARGET messages it was in and the range of the
  properties it got (health, energy and so on).
- `aggro_distances` are how far from the player it was when it started to
  fight.
- `deaths` and `drops`: what it dropped when it died with how often.
