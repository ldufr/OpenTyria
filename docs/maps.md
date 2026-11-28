# Maps

Each map the server knows is described by `data/maps/<map id>.json`: its map
file, spawn points, the intro played on a first entry and the agents it starts
with. The format is described in `code/OpenTyria/GmMapManifest.h`. The files are
built into the executable. To add one put it in `data/maps/` and list it in
`code/OpenTyria/GmMapManifests.h` and `code/OpenTyria/win32/OpenTyria.rc`. The
unit tests fail when one of the lists misses a file.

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

### Recent actions

Above "Still needed" the window shows where you are and the last five things
you did that the mapper follows: entering a map, talking to an NPC, picking a
dialog choice, getting a new dialog, and opening a merchant or weaponsmith
window. An action that took a line off "Still needed" is highlighted and ends
with "(needed)". The same action again only moves back to the top.

Your position is read from the client's memory about four times a second. If
the mapper can't read it the window says "where you last walked to". The
position then comes from the messages: the spot you clicked to walk to or the
NPC you talked to.

The mapper doesn't follow the routes of monsters.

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
| NPC | A friendly NPC you haven't talked to. It may be a merchant or have a dialog. | Talk to it. An NPC that only says a line can stay on the list. |
| Gadget, Item | The model of a gadget or the weapon of an NPC wasn't sent. | Enter the map again. |
| Cinematic | A cinematic was skipped every time it played. What its actors do is only recorded when it runs to its end. | Make it play again (with a character at the same point of the story) and don't skip it. |

The mapper can't read the names of NPCs. They're encoded strings that only the
game's data files turn into text, so each NPC is shown by its NPC id and its
position. Dialogs depend on your character's quests. A dialog you can only see
at another point of the story needs a character that's at that point.

### The files

Everything is in `mapper/` in the app data folder (`~/.local/share/opentyria/mapper/`
on Linux or `%LOCALAPPDATA%\OpenTyria\mapper\` on Windows). Press "Open folder"
to open it.

| File | What it holds |
| --- | --- |
| `<map id>.json` | The manifest. It's written like `Mapper gen-map-population` writes it. A file that's already there keeps everything but its population. A new one starts from the built-in manifest so it keeps its spawn points and intro. |
| `<map id>.npcs.json` | The dialogs, quest markers, merchant stock and weaponsmith fees of the NPCs. The manifest has no room for them yet. Strings are encoded like in the manifest. `after` is the dialog id you picked to get a dialog (0 when you started talking). `picked` holds the dialog ids you picked. |
| `<map id>.cinematics.json` | The cinematics played on the map, one per script. Only written once the map has one. See below. |
| `<map id>.jsonl` | Every message exchanged on the map over every visit. It's read again when you come back to the map, even in a later session. |

The trace of the whole session is in `traces/mapper-<time>.jsonl`. It holds your
real account and character ids, and so do the `.jsonl` files of the maps. Don't
publish them.

Each visit of a map is merged with the earlier ones. An agent of a later visit
is the same one as an earlier agent when it has the same model and stands at the
same place, or when it has the same model and the same agent id (an NPC that
walks around). Every other agent is added.

An instance is recorded on the map it was loaded for even when the server then
says the client is on another map. The Nightfall intro for example is an
instance of map 514 that shows Island of Shehkah (490) and plays a cinematic
before it sends you to 490. It's recorded on 514.

### Cinematics

The official servers play a cinematic when a map loads (an intro) or later when
you walk somewhere, talk to an NPC, or pick a dialog choice. The server sends a
script for the camera and the lines that are said. Then it plays the actors like
in a normal game: it creates agents, moves them, makes them fight, and removes
them. Those actors aren't part of the map so they're left out of the
population. An agent the cinematic created that's still there when it ends is
kept. The doors and other map objects a cinematic opens or closes are left out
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
| `map_unlocked`, `mission_completed` | Whether the map was in the character's unlocked maps and its mission in the completed ones. |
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

OpenTyria only plays an intro from the `first_entry_cinematic` of a manifest
(see `code/OpenTyria/GmCinematics.h`). It doesn't play the actors of a timeline
yet.

### Using what was recorded

Copy the manifest to `data/maps/<map id>.json` to build it into OpenTyria (a new
map also has to be listed as described at the top) or to `hosted/<map id>.json`
to try it on your own server first. Look at the diff before you commit it.

### Importing older traces

`Mapper replay` reads traces as if the client played them now. That covers
traces recorded with `trace-packets`, a session trace of the mapper or the
`.jsonl` of a map. It saves the maps they enter and prints what each map still
needs:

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
