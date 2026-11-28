# Command line usage

Every step is also a command (`OpenTyria help` lists them):

```sh
OpenTyria migrate                       # create the database or apply new migrations
OpenTyria seed                          # recreate the database from the migrations
OpenTyria gen-keys -o FILE              # new keys in a file
OpenTyria import-keys FILE              # replace the keys in the database with FILE's
OpenTyria export-keys --public -o FILE  # the keys a client needs, without the private key
OpenTyria patch-gw Gw.exe [FILE]        # writes Gw.custom.exe
OpenTyria webgate                       # the login webgate
OpenTyria server --data-dir DIR         # the server alone, without the GUI
OpenTyria server --trace-msgs           # also record every message with the clients
OpenTyria backup [-o FILE]              # gzip compressed copy of the database
OpenTyria restore FILE                  # replace the database with a backup
OpenTyria sqlite3 ~/.local/share/opentyria/database.db  # the sqlite3 shell
```

The reverse engineering tools attach to a running 32-bit `Gw.exe` with the
Windows debugging API so they need a Windows build.

On Linux run that build under the same Wine as the client.
 - For a client started with `wine Gw.exe` use `wine build/windows/debug/OpenTyria.exe trace-packets ...`.
 - For the Steam client under Proton use `.claude/skills/trace-official-client/scripts/trace-proton.sh`
  which builds a 32-bit tracer and runs it with the game's Proton and prefix.

```sh
OpenTyria trace-packets [--proc Gw.exe] [--trace-cmsg]   # print and log the client's messages
OpenTyria trace-pathfinding [--proc Gw.exe]              # print the path finding calls
OpenTyria dump-msgdefs [--out-dir code/OpenTyria]        # regenerate msgdefs.c from the client
OpenTyria draw-map [--camera]                            # draw the walkable mesh of the map
OpenTyria packet-diff                                    # compare a client buffer to a capture
```

Each also takes `--pid PID` to pick one client when several are running.

`trace-packets` also writes every message it sees to
`%LOCALAPPDATA%\OpenTyria\traces\trace-packets-<client>-<time>.jsonl` with one
JSON object per line (time, client, hook, channel, header, name, the decoded
fields and the message bytes in hex). The file is on by default in debug builds.
Pass `--log` to turn it on in a release build, `--no-log` to turn it off and
`--log-file PATH` to write somewhere else. `--quiet` leaves out the line it
prints for every message. Outside the repository it uses the message names
built into the executable since `code/OpenTyria/opcodes.h` isn't there.

To record maps from the official client use the mapper instead. It attaches by
itself and follows you from map to map (see [maps](maps.md)).

One command regenerates a committed source file. Run it from the repository
root on any platform:

```sh
OpenTyria gen-msgnames -o code/OpenTyria/msgnames.h      # after changing opcodes.h (or `make msgnames`)
```

The mapper (see [maps](maps.md)) has the command that writes map manifests:

```sh
Mapper gen-map-population TRACE MAP_ID [NAME] -o data/maps/<MAP_ID>.json
```

`gen-map-population` reads an official `trace-packets` trace and writes the
NPCs, gadgets, items, map objects and instance manifest of the map MAP_ID into
its manifest. When the file exists only its population is replaced. The map
file, spawn points and intro stay as they are. A new file gets the map file and
spawn point of the trace.