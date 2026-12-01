# Items

One file per item named after its model id (`f<file id>` for an item without
one). `Mapper extract --out data` writes them from what the mapper recorded on
every map (see `docs/maps.md` and `code/mapper/MapperExtract.c`). OpenTyria
doesn't read them yet.

`definitions` holds every different item seen with that key: the fields of its
CREATE_NAMED_ITEM or CREATE_UNNAMED_ITEM (`unnamed`) written like the items of a
map manifest. `sources` says where each came from: `drop` (the NPC that dropped
it), `chest` (the gadget's model), `merchant` and `trader` (with the price of the
window), `quote` (the price a trader quoted), and `ground`, each with its map and
how often.
