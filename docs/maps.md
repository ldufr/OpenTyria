# Maps

Each map the server knows is described by `data/maps/<map id>.json`: its map
file, spawn points, the intro played on a first entry and the agents it starts
with. The format is described in `code/OpenTyria/GmMapManifest.h`. The files are
built into the executable. To add one put it in `data/maps/` and list it in
`code/OpenTyria/GmMapManifests.h` and `code/OpenTyria/win32/OpenTyria.rc`. The
unit tests fail when one of the lists misses a file.

A manifest may also have a `story`: the map's quests, mission objectives and
what its NPCs say and do when they're talked to, with conditions on the
character's quest log (`code/OpenTyria/GmStory.h`). It's written by hand from
the mapper's `<map id>.npcs.json`, `.quests.json` and `quests/`. The mapper
keeps it when it writes the manifest again. The quest log and the objectives
are kept in the database for each character. Until the events that move a
quest on are in (a place reached, mobs killed) the chat command
`/quest <quest id> <stage>` puts a quest at a stage and `/quest <quest id> done`
completes it (see [chat commands](chat-commands.md)). The story's `on_item`
hooks run when the player opens a chest, picks up an item or equips one (the
weapon of the chest of 490 sets the flag Kormir's lines wait for).

A chest of the population has `chest`: the value of GAME_SMSG 277 once it's
open and the items it drops. The mapper writes it when the client opened the
chest in the trace (an item whose `ITEM_DROP_SOURCE` names the gadget). The
server opens a chest once per instance and drops its items for the player who
opened it. Each drop has the primary profession of the player it was recorded
with (`{"item": "i24", "profession": 10}`) because the chest of 490 gives a
weapon of the player's profession. The mapper keeps the first opening of each
profession so open the chest with a character of every profession you want.
A player whose profession wasn't recorded gets the drops of the first one. The
items the player picks up are kept in the database with their name and
modifiers.

An NPC type of the population has `combat` when its agents fought in the trace:
their max health, the time between their attacks, the damage of their hits,
the experience their death gave and what they dropped with how often. The
mapper writes it and the server plays the mobs of the hostile teams with it
(`code/OpenTyria/GmCombat.c`). A mob aggroes the players within 1000 units and
fights them in melee. Its death gives the experience and drops its items, each
as often as it dropped in the trace. The body goes 45 s later. A player who
dies loses 15 morale and is resurrected 12 s later at the closest of the
manifest's `resurrection_points` (written by hand like the spawn points). The
morale comes back 15 at a time every 60 s like it did on 490. The story's
`on_death` hooks run when a mob dies or when its body goes (door 3 of 490 opens
with the body of the first mob). The allies don't fight yet and the mobs don't
patrol or use skills.

To change a map on your own server without rebuilding put its manifest in
`hosted/<map id>.json` in the app data folder (`~/.local/share/opentyria/hosted/`
on Linux or `%LOCALAPPDATA%\OpenTyria\hosted\` on Windows). The server reads it
each time it starts an instance of the map. A hosted file that's invalid or for
another map is logged and the built-in manifest is used instead. Players get
whichever manifest the server picked through the usual game messages so they
need nothing installed.

## Recording maps with the mapper

The mapper is a separate program that watches the unmodified client while you
play on the official servers. It writes a manifest for every map you enter. You
don't have to say which map you're on: it follows you from map to map. It also
lists what it knows is still missing on each map. This includes NPCs you haven't
talked to, quest givers whose dialog you haven't seen and merchants whose stock
didn't come. It also records the cinematics played on each map with what was
going on when they started.

### Building it

```sh
make mapper            # build/linux/debug/Mapper and build/windows-x86/debug/Mapper.exe
make mapper-windows    # only the Windows build
```

`Mapper.exe` is a 32-bit Windows program. On Windows it's the whole mapper. On
Linux the `Mapper` window runs it with the game's Proton to attach to the
client, so the Linux mapper needs both files. It looks for `Mapper.exe` next to
`Mapper` first, then in `build/windows-x86/<config>/` and you can point
`MAPPER_TRACER` at another copy. The Windows build needs `i686-w64-mingw32-gcc`
(`mingw-w64-gcc` on Arch, `gcc-mingw-w64-i686` on Debian and Ubuntu). The Linux
window needs GTK 3 like the launcher does. `make NO_GUI=1 mapper-linux` builds
one without a window that only has `Mapper replay`.

### Recording

1. Start the mapper: `build/linux/debug/Mapper` on Linux or `Mapper.exe` on
   Windows. Leave "Attach to Gw.exe automatically" on.
2. Start Guild Wars as usual (from Steam on Linux). The mapper attaches about ten
   seconds after `Gw.exe` starts and shows "Attached". Attach before you enter a
   map. The map file, the spawn point and the instance manifest are only sent
   while a map loads.
3. Log in and play. The window shows the map you're on with the number of NPC
   types, NPCs and gadgets, items and map objects found so far.
4. Walk everywhere. The official servers only send the agents near you, so an
   NPC you never got close to isn't recorded.
5. Work through the "Still needed" list. Each line says what to do and where.
   The distance and the direction ("N", "SE" and so on or "Here" when it's
   close) are from where you are and the nearest come first. North is the top
   of the game's map.

The files are saved every 30 seconds while something new is found, when you
leave a map and when you close the mapper. Close the mapper or press "Detach"
before you close the client. The mapper then removes its breakpoints so the
client keeps running. "Detach" also turns off attaching automatically.

The mapper only records the unmodified client. It refuses a client patched for
OpenTyria (`Gw.custom.exe`).

### The list of maps

The window lists every map OpenTyria knows (`MapIdDefs` in
`code/OpenTyria/GmMaps.h`), whether you recorded it or not. Type a map id or
part of a name to filter the list. "Recorded only" leaves out the maps with
nothing recorded. Click a column to sort by it. Pick a map to see its counts
and what it still needs. "Show the current map" goes back to the map you're on.

Gw.dat and Gw.snapshot can't give this list. They hold files by file hash, and
nothing in them says which map ids exist. The table of maps is part of Gw.exe.

A map whose id isn't in `MapIdDefs` is recorded like any other. It's listed as
"Add to OpenTyria" and its first need says to add the id. OpenTyria refuses
that map until the id is in `GmMaps.h`, and its manifest can only go to
`data/maps` after that. Its `<map id>.json` is written again from the trace at
every save since OpenTyria can't read it yet.

### The skills

The "Skills" tab next to "Maps" lists every skill of the professions with what
was recorded of it on every map. OpenTyria reads the stats of every skill
(energy, activation, recharge and so on) from Gw.exe. What the server sends
when a skill is used and for its effect only comes from a recording. So each
skill needs a use by the player:

| Status | Meaning |
| --- | --- |
| Used by the player | You used it and the server did it: `SKILL_ACTIVATE` for you or the swing of your attack skill. This is what OpenTyria needs. |
| Used by an NPC | Only an NPC used it: property 60 (a cast) or 48 (an instant skill) or the property 50 of an attack skill. It shows how NPCs use it but not what your skill bar gets. |
| Its effect was seen | Only its `EFFECT_APPLIED` on you: someone used it on you. |
| Refused | You used it and the server refused it every time (`SKILL_INTERUPTED`, for example an attack skill without a foe as the target). Use it again the right way. |
| Not recorded | Nobody used it with the mapper attached. |

"Not used by the player yet" leaves out the skills you already used. "All
skills" adds the skills without a profession (monsters and environment) and
the PvP copies. The columns count the uses by you, by NPCs, the effects on you
and the maps. Use a skill a few times: on a foe, on yourself and while you walk
if it can be.

`Mapper skills` prints the same list (`--all` for every skill and `--json`
for JSON).

### Recent actions

Above "Still needed" the window shows where you are and the last five things
you did that the mapper follows: entering a map, talking to an NPC, picking a
dialog choice, getting a new dialog, and opening a merchant or weaponsmith
window. An action that took a line off "Still needed" is highlighted and ends
with "(needed)". The same action again only moves back to the top.

Your position is read from the client's memory about four times a second. If
the mapper can't read it the window says "where you last walked to". The
position then comes from the messages: the spot you clicked to walk to or the
NPC you talked to. The tracer then writes a `player_pos_unreadable` line with
the step of the read that failed into the trace and the mapper's log shows it.

The mapper doesn't show the routes of monsters in the window. It records them
in `<map id>.mobs.json` (see below).

### The map

Next to "Still needed" a small map shows the walkable area of the map picked in
the list with a dot for every line that has a position (the color says its
kind) and a red dot for you when you're on that map. North is at the top. Click
a dot to find its line in the list and pick a line to ring its dot.

The view follows what's still needed and you. Turn the mouse wheel to zoom and
drag to move it. It then stays where you left it until you double-click it.

The walkable area comes from the game's files (`Gw.dat` and `Gw.snapshot`) in
the Guild Wars folder picked in the OpenTyria launcher. Without one the mapper
tries the usual install folder. A map file often holds a whole region so the
area around the map you're on is drawn too. A map the mapper never entered
only has a map file when OpenTyria has a manifest for it.

### What "Still needed" means

| Kind | Meaning | What to do |
| --- | --- | --- |
| Add map id | The map id isn't in `MapIdDefs` in `code/OpenTyria/GmMaps.h`. | Add it there. Then add the manifest to `data/maps`. |
| Map | The messages sent while the map loads are missing. You attached while you were already on the map. | Travel to the map again. Changing district works. |
| Quest giver | An NPC has a quest marker and you haven't seen its dialog. | Talk to it. |
| Merchant | A merchant window opened without its stock. | Talk to the merchant again. |
| Dialog | An NPC's dialog has choices you haven't picked. | Talk to it again and pick the other choices. |
| NPC | A friendly NPC you haven't talked to. It may be a merchant or have a dialog. | Talk to it. An NPC that only says a line can stay on the list. A map where you never moved or did anything outside a cinematic (an instance that only plays one like 514 and 556) doesn't list its NPCs. |
| Gadget, Item | The model of a gadget or the weapon of an NPC wasn't sent. | Enter the map again. |
| Cinematic | A cinematic was skipped every time it played. What its actors do is only recorded when it runs to its end. | Make it play again (with a character at the same point of the story) and don't skip it. |

The list and the recent actions show an NPC by its name and its NPC id
("Kormir (NPC 4916)"). The names come from the game's files (see "Names"
below). Without them an NPC is shown by its NPC id only. Dialogs depend on your
character's quests. A dialog you can only see
at another point of the story needs a character that's at that point.

### The files

Everything is in `mapper/` in the app data folder (`~/.local/share/opentyria/mapper/`
on Linux or `%LOCALAPPDATA%\OpenTyria\mapper\` on Windows). Press "Open folder"
to open it.

| File | What it holds |
| --- | --- |
| `<map id>.json` | The manifest. It's written like `Mapper gen-map-population` writes it. A file that's already there keeps everything but its population. A new one starts from the built-in manifest so it keeps its spawn points and intro. A map without one gets its map file and spawn point from the first INSTANCE_LOAD_SPAWN_POINT and `is_explorable` from the first INSTANCE_LOAD_INFO. |
| `<map id>.npcs.json` | The NPCs: their dialogs with the quest logs each was seen with, quest markers and how they changed, what they say, the stock of the merchants, the prices traders quoted, the trades, and what talking to them and each dialog choice made the server send back (see below). |
| `<map id>.world.json` | The spawn points by the map the player came from, where the player left the map and to which map, the map objects that changed during play, the gadgets (signposts and chests with what came out of them), the mission, and the items found on the ground. |
| `<map id>.mobs.json` | What the NPCs did: where they walked on each visit, when they started to fight and how far from the player they were, the skills they used, their health and other properties, deaths, and drops. The agents spawned during play are listed here too. |
| `<map id>.quests.json` | The quests the server told about on the map with the NPCs that give them and those they're completed with. |
| `<map id>.cinematics.json` | The cinematics played on the map, one per script. Only written once the map has one. See below. |
| `<map id>.skills.json` | The skills used on the map: by you (`player_asked` and `player_uses`), the uses the server `refused`, by NPCs (`npc_uses`) and their `effects` on you, with the status of "The skills" above. Only written once a skill was used. |
| `archive/<map id>/<session>.jsonl.gz` | Every message exchanged on the map. All the files of a map are read again when you come back to it, even in a later session. |
| `quests/`, `mobs/`, `items/` | What isn't about one map (see "Quests, mobs and items" below). |
| `names.json` | The English name of every NPC type, item, and quest with its id (see "Names" below). |
| `legacy/<map id>.jsonl` | The message files of an older mapper. They're converted to the archive the first time and moved here. Delete them once you're happy with the archive. |

The trace of the whole session is `traces/mapper-<time>.jsonl` while the
mapper is attached. It's compressed to `traces/mapper-<time>.jsonl.gz` when the
tracer stops. It holds your real account and character ids, and so does the
archive. Don't publish them.

The other files leave out your character's name. Where the server put it in a
text (an NPC that greets you for example) they have `{player_name}` instead.
The game's encoded texts are written like the manifest writes text: an array
of their UTF-16 code units. They hold surrogates that don't make pairs which
`jq` and other strict JSON readers refuse. A text of printable ASCII stays a
string.

Each visit of a map is merged with the earlier ones. An agent of a later visit
is the same one as an earlier agent when it has the same model and stands at the
same place, when it has the same model and the same agent id, or when it has the
same model and is first seen on the way an earlier one walked (an NPC that
patrols). Every other agent is added. An agent is placed where it was first
seen. A sighting made while the map loads replaces that since the agents then
stand where they spawn.

An instance is recorded on the map it was loaded for even when the server then
says the client is on another map. The Nightfall intro for example is an
instance of map 514 that shows Island of Shehkah (490) and plays a cinematic
before it sends you to 490. It's recorded on 514.

### What's left out of the population

The population is what a map starts with. These agents are seen while you play
but aren't part of it:

- Players and their minipets.
- Items on the ground: loot and dropped items. They're in
  `<map id>.world.json` (`ground_items`) or with the NPC or chest they came from.
- Heroes and henchmen of your party.
- Agents created close to you more than five seconds after the map loaded:
  spirits, summons, and ambushes. The official servers send the agents that
  come into range from about 4000 units away so an agent created closer than
  3500 units was spawned there. They're in `<map id>.mobs.json` with `spawned`.

A ranger's pet comes with its owner while the map loads so it can't be told
apart from an ally of the map yet. Check the allies (team `play`) of a new
manifest by hand.

The map objects (doors, gates and levers) sent while the map loads or with the
agent they belong to are their initial state in the manifest. One sent later is
a change during play, for example a gate a quest opens. It's in
`map_object_changes` of `<map id>.world.json` with the visit and the time after
the map loaded.

### What the player's actions caused

The official servers don't say why they send something. So after you talk to an
NPC, pick a dialog choice, use a gadget, open a chest, ask a trader for a quote
or buy and sell, the mapper keeps what the server sent in the next three seconds
until you do something else. Moving and pointing at agents don't count as
doing something else. When you talk to an NPC the three seconds start when it
answers (its dialog, what it says, or its window) since you often click it from
afar and walk to it. It waits up to 15 seconds for that and leaves out what came
during the walk. Movement, combat, and the other players are left out. Those
messages are an outcome. The same messages seen again only count
once more (`seen`). Each outcome has the quest log from before the action
(`quests_before`).

| Where | What |
| --- | --- |
| `on_talk` of an NPC or a gadget | What talking to it caused: its dialog, a merchant window, a cinematic, a quest. |
| `choices` of an NPC | What each dialog choice caused: the next dialog, `QUEST_ADD` (it gives the quest), `QUEST_REMOVE` with gold and items (the reward), a travel, a henchman joining. |
| `quotes` of a trader | The price quoted for each item with the request. |
| `trades` of a merchant | `TRANSACT_ITEMS` and what came back: gold and items. |

A quest marker (`marker_changes`) is kept each time it changes or goes away with
the dialog choice picked just before and the quest log. The NPC text
(`speech`) is `CHAT_MESSAGE_NPC`, `AGENT_UPDATE_SPEECH_BUBBLE` and
`AGENT_DISPLAY_DIALOG`.

### Leaving a map

`exits` in `<map id>.world.json` holds where you were when you left the map,
how, and the map you went to (`to_map_id`). `kind` is what you did last in the
30 seconds before the map changed: `portal` (you walked), `travel` (the world
map), `mission`, `return` (back to the outpost), `guild_hall`, `dialog` (an NPC
sent you), `district` (the same map again), or `unknown` (the server moved you,
after a cinematic for example). Walk through every portal of an explorable area
to get them all. `spawn_points` holds where you arrived with the map you came
from (`from_map_id`, 0 when it isn't known).

### Mobs

`<map id>.mobs.json` lists every NPC that walked, fought, died or was spawned
during play.

| Field | Meaning |
| --- | --- |
| `visits[].track` | Where it walked: `[ms after the map loaded, x, y, plane]` about every 100 units. That's its patrol. |
| `visits[].aggro` | The first time in the visit an NPC of a hostile team was in a combat message: when and how far from you it was. |
| `skills` | The skills it used by the header of the skill message. The names of 226 to 231 aren't confirmed (see `opcodes.h`). |
| `combat` | `AGENT_PROPERTY_UPDATE_*_TARGET` and `AGENT_PROJECTILE_LAUNCHED` by property and by the field it was in (1 or 2). Which of the two agents casts isn't confirmed. |
| `properties` | The range of every `AGENT_PROPERTY_UPDATE_INT` and `_FLOAT` it got (health, energy and so on). |
| `deaths`, `drops` | It died when bit 0x10 of `AGENT_UPDATE_EFFECTS` got set. An item whose `ITEM_DROP_SOURCE` names it is its drop. The server doesn't send that for every drop so an item without one that appeared within five seconds and 600 units of a death is that NPC's drop. Gold is defined by `ITEM_UPDATE`. `reserved` counts the drops `ITEM_UPDATE_OWNER` gave to someone. |

The agents of a cinematic aren't mobs. What they do is in the cinematic's
timeline.

### Quests, mobs and items

`Mapper extract` reads every map of the archive and writes what isn't about one
map into `quests/`, `mobs/`, `items/`, and `names.json`. The mapper runs it
after it saved the run each time it detaches from the client (with the Detach
button or when Gw.exe closes) and when it closes. `Mapper replay` runs it when
it's done.

| File | What it holds |
| --- | --- |
| `quests/<quest id>.json` | The quest's `QUEST_ADD`, `QUEST_GENERAL_INFO`, name, description, and markers, the NPCs that give it (map, NPC, dialog choice), and those it's completed with and the reward. |
| `mobs/<npc id>.json` | The NPC type: its `NPC_UPDATE_PROPERTIES` (level and profession among them), the maps it's on, its teams, skills, combat, properties, deaths, drops, and aggro distances. |
| `items/<model id>.json` | An item with every definition seen and where it came from: `drop` (with the NPC), `chest`, `merchant` and `trader` (with the price), `quote`, and `ground`. Items without a model id are `f<file id>.json`. |

`Mapper extract --out data` writes them into the repository's `data/quests`,
`data/mobs` and `data/items` (and `names.json` into `data/names.json`). Look at the diff before you commit it. OpenTyria
doesn't read them yet.

### Names

The server only sends encoded strings. The client turns them into text with
Gw.dat and so does the mapper: it reads Gw.exe, Gw.dat, and Gw.snapshot in the
Guild Wars folder picked in the launcher (`code/mapper/MapperText.c` describes
how). Every file that has an encoded name also has its English text next to it:

| Where | Field |
| --- | --- |
| NPCs of `<map id>.npcs.json` and agents of `<map id>.mobs.json` | `name_text`: the name the agent shows (its `AGENT_UPDATE_NPC_NAME` or the name of its NPC type) |
| Items everywhere (stock, drops, chests, `items/`) | `name_text` |
| `mobs/<npc id>.json` | `name_text` (the name of the NPC type in `NPC_UPDATE_PROPERTIES`) and `agent_names` (the names its agents got) |
| `quests/<quest id>.json` and `<map id>.quests.json` | `name_text`, `giver_text`, `objectives_text`, and `description_text` |

The name of an NPC type is often generic ("Weaponsmith") and its agents get
their own ("Arthur Ayala [Weapons]"). `names.json` has both:

```json
{"npc_id": 1471, "name": "Weaponsmith", "agent_names": ["Arthur Ayala [Weapons]", "Elias [Weapons]"], "maps": [148]}
```

`Mapper extract` writes `names.json` with `quests/`, `mobs/`, and `items/`. It
lists the NPC types, items, and quests the archive has seen. A name is `null`
when its text isn't in the game's files. The manifests keep only the encoded
names.

`Mapper text` decodes one string or a whole trace:

```sh
# The words of a "name" array of a manifest
Mapper text 33025,18089,59806,36616,8252        # Kormir
# A trace with "texts": {"<field index>": "<text>"} added to every line
# that has an encoded string
Mapper text --trace trace.jsonl -o trace.text.jsonl
jq -c 'select(.texts) | [.name, .texts]' trace.text.jsonl
```

The field index of `texts` is the index in `fields` (indices inside nested
fields are joined with dots). `--gw-dir DIR` reads the game's files from
another folder. The texts keep the markup the client reads such as `{s}` in
quest objectives. Plurals and the feminine forms are dropped.

### The archive

The archive keeps every message but the noise:

- `WORLD_SIMULATION_TICK`, the pings, and the heartbeat are left out. They're a
  third of a trace and say nothing about the map.
- `data` (the message as the client holds it in memory) is left out unless the
  message has no name or its fields are truncated. `src`, `client`, `exact`,
  and `size` are left out too.
- Movement is kept: the way the NPCs walk is their patrol and the way you walk
  is what aggro is measured against. Your position from the client's memory is
  kept about once a second.
- The mapper adds `map_enter` and `map_exit` lines (`"hook":"mapper"`) so a map
  can be read on its own.

A file is a series of gzip members, one for every save, so a crash only loses
what wasn't saved yet. `zcat` or Python's `gzip` module read it. An hour of
play takes a few hundred KB.

To look for patterns put the archive in an SQLite database:

```sh
build/linux/debug/Mapper index                      # mapper/index.db
build/linux/debug/Mapper index --db /tmp/index.db   # somewhere else
build/linux/debug/OpenTyria sqlite3 ~/.local/share/opentyria/mapper/index.db
```

The table `messages` has `map_id`, `file`, `seq` (the line in the file), `time`,
`hook`, `channel`, `header`, `name`, `agent` (the first agent of the fields),
and `line` (the line as it is). SQLite's JSON functions read the fields:

```sql
-- The messages sent within two seconds after each dialog choice.
SELECT c.map_id, json_extract(c.line, '$.fields[0].v') AS dialog_id, m.name, json_extract(m.line, '$.fields')
FROM messages c JOIN messages m ON m.map_id = c.map_id AND m.file = c.file
  AND m.seq > c.seq AND m.time <= strftime('%Y-%m-%dT%H:%M:%fZ', c.time, '+2 seconds')
WHERE c.name = 'GAME_CMSG_SEND_DIALOG' AND m.hook = 'recv';

-- The messages without a name, most common first.
SELECT header, count(*) FROM messages WHERE name = 'unknown' GROUP BY header ORDER BY 2 DESC;
```

### Cinematics

The official servers play a cinematic when a map loads (an intro) or later when
you walk somewhere, talk to an NPC, or pick a dialog choice. The server sends a
script for the camera and the lines that are said. Then it plays the actors like
in a normal game: it creates agents, moves them, makes them fight, and removes
them. Those actors aren't part of the map so they're left out of the
population. An agent the cinematic created that's still there when it ends is
kept unless the server transfers you to another map right after the end. Some
maps only play a cinematic (the Nightfall intro on 514 and the one on 556) and
the agents they leave at the end are never seen in play. The doors and other map objects a cinematic opens or closes are left out
too.

Nothing in the messages says why a cinematic started. So for each one
`<map id>.cinematics.json` keeps what the server had told the client by then in
`triggers`:

| Field | Meaning |
| --- | --- |
| `kind` | The mapper's guess. `entry` when it came with the map before you did anything, `dialog` or `interact` when you picked a dialog choice or talked to an NPC less than 10 seconds before, and `walk` otherwise. |
| `instance_map_id`, `shown_map_id` | The map the instance was loaded for and the one the server then said you're on. |
| `spawn_cinematic_flag` | The spawn point's byte that tells the client a cinematic comes with the map. |
| `ms_after_load` | The time since the map finished loading. |
| `map_unlocked`, `mission_completed` | Whether the map was in the character's unlocked maps and its mission in the completed ones. The server sends that list once after the login so the mapper gives a copy of it to each later map of the session when it finishes loading. The copy is in the map's archive. |
| `last_action` | The last thing you did: `dialog` with the dialog id and the NPC, `interact` with the NPC, `move` with where you clicked, or `none`. `ms_before` is how long before the cinematic. |
| `player_position` | Where you were. `player_position_live` is false when it's only where you last clicked or the spawn point. |
| `quests` | The quest log: the quest ids with the flags the server sent for them. |
| `objectives` | The mission objectives and whether they were completed. |

The same cinematic seen again (the same script) adds one more entry to
`triggers`. The condition is what those entries have in common. Recording the
map with a character that doesn't get the cinematic shows what's different.

The rest comes from the first recording watched to the end: `script`, `texts`
(the line id, the agent that says it, and that agent's model), `actors` (every
agent the cinematic created with when it was created and removed),
`duration_ms`, where your character ends up (`end_position` and
`end_direction`), and `timeline`. The timeline holds every message of the
cinematic but the pings and the simulation ticks with its time `t` in ms from
the first one. The server needs those messages to play the actors.

OpenTyria plays the `first_entry_cinematic` of a manifest when a character
enters the game for the first time and the `entry_cinematic` on every entry
(see `code/OpenTyria/GmCinematics.h`). An `entry_cinematic` can show another
map (`shown_map_id`), start some time after the map loaded (`start_ms`), and
send the player to another map when it ends (`then_transfer_to`). 514 and 556
use them. Their values come from the `triggers` of the cinematics file.
`camera_agent_id` is the agent the timeline's first `WORLD_UPDATE_CONTROLLED_AGENT`
gives the control to (85 on 514 and 96 on 556). With it the server sends the
player's character again when the cinematic starts and gives back the energy
regeneration and the speed when it ends like the official servers do. It
doesn't play the actors of a timeline yet so the lines of a speaker that isn't
on the map aren't sent.

### Using what was recorded

Copy the manifest to `data/maps/<map id>.json` to build it into OpenTyria (a new
map also has to be listed as described at the top) or to `hosted/<map id>.json`
to try it on your own server first. Look at the diff before you commit it.

### Importing older traces

`Mapper replay` reads traces as if the client played them now. That covers
traces recorded with `trace-packets`, a session trace of the mapper (`.jsonl`
or `.jsonl.gz`) and the files of the archive. It saves the maps they enter into
the archive (`archive/<map id>/replay-<trace name>.jsonl.gz`, written again when
the same trace is replayed again), writes `quests/`, `mobs/` and `items/`, and
prints what each map still needs:

```sh
build/linux/debug/Mapper replay official-map.jsonl              # into the mapper folder
build/linux/debug/Mapper replay official-map.jsonl --out DIR    # somewhere else
```

### When it doesn't attach

The text at the top of the window says why.

- "PROTON_USE_WOW64=1": remove it from the Steam launch options of Guild Wars
  and restart the game. The client exits when a debugger attaches in that mode.
- "Mapper.exe ... wasn't found": run `make mapper-windows`.
- "Expected the official client": the running client is patched for OpenTyria.
- The tracer stopped while it looked for its patterns: the client was still
  starting. The mapper tries again after ten seconds.

The mapper runs `Mapper.exe trace` with the Wine of the Proton the game runs
with and the game's prefix (`steamapps/compatdata/29720/pfx`). It finds both
from the running `Gw.exe`. The trace goes to the Linux app data folder through
the prefix's `Z:` drive.
