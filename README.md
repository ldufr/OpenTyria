# OpenTyria

OpenTyria aims to be a simple server that runs the full stack needed for a
Guild Wars client to connect to it. Some design decisions limit scalability,
but they were chosen deliberately because they keep the solution simple.

## Application data

Everything OpenTyria writes for itself goes to its data folder:

- Linux: `~/.local/share/opentyria/` (or `$XDG_DATA_HOME/opentyria/`)
- Windows: `%LOCALAPPDATA%\OpenTyria\`

## How to use

### Prepare the game files

Download all available game data.

Run `steam -applaunch 29720 -image` if the game is installed through Steam.

Otherwise run `Gw.exe -image`.

### Build OpenTyria

The simplest way to build is to open this repo in a [devcontainer](https://marketplace.visualstudio.com/items?itemName=ms-vscode-remote.remote-containers) in VS Code then run `make`.

**With Visual Studio (Windows):** open `vc/OpenTyria.sln` and build. The binary
ends up in `vc\x64\<Configuration>\OpenTyria.exe` (or `vc\<Configuration>\` for
Win32).

**With make (Linux or Windows via MinGW-w64):** the Linux GUI needs the GTK 3
development files (`libgtk-3-dev` on Debian/Ubuntu. `gtk3` on Arch/Fedora).

```sh
make                      # build/linux/debug/OpenTyria
make windows              # build/windows/debug/OpenTyria.exe
make all-platforms        # both
make CONFIG=release all-platforms
make NO_GUI=1             # Linux without GTK (command line only)
make tests && ./build/linux-tests/debug/OpenTyria-tests
```

### Run OpenTyria

Start `OpenTyria` with no arguments to open the launcher window.

The application will create your database, generate your keys, then look for the Guild Wars
data folder in one of these locations:

 - Linux: `~/.steam/steam/steamapps/common/Guild Wars/`
 - Windows: `C:\Program Files (x86)\Steam\steamapps\common\Guild Wars\`
 - Windows: `C:\Program Files (x86)\Guild Wars\`

**Settings** in the top-left corner opens the settings:

- **Guild Wars data folder** to manually specify the location of the Guild Wars data folder.
- **Back up** writes a gzip compressed copy of the database to `backups/` in
  the data folder. It also works while the server runs.
- **Restore** replaces the database with a backup you pick and runs the checks again.
- **Reset database** erases every account, character, and item and recreates
  the database. The settings, the added servers, and the log are kept.
- **Clear log** erases the log saved in the database's `logs` table.

If you want only to start the local server so other people can connect to your server:
use the **Start server** button.

The **Play** button:

1. starts the webgate and the server unless they are already running
2. patches `Gw.exe` with the keys into `Gw.custom.exe` in the data folder
3. launches `Gw.custom.exe -authsrv 127.0.0.1 -portal 127.0.0.1`. On Linux it
   runs through `wine`; set `OPENTYRIA_WINE` to use another wine binary (for
   example Proton's).

### Command line

Refer to the [command line documentation](docs/command-line.md).

### Map manifests

Refer to the [maps documentation](docs/maps.md).

### Chat commands

Refer to the [chat commands documentation](docs/chat-commands.md).

## Hosting your server

Open the **Servers** menu to edit your server or add other servers.

- **Name** is what other players see for your server ("My Server" until you
  change it).
- **Address** is the host name or IPv4 address other players connect to. Leave
  it empty to use the public address the launcher looks up with
  [api.ipify.org](https://api.ipify.org). A change applies the next time the
  server starts.
- **Players** is how many players are logged in. The launcher asks the other
  servers once a minute.
- The ↻ button regenerates the keys. Players who added your server must add it
  again with the new connection details.
- The copy button copies the connection details: the name, the address, and
  the keys other players need. The private key is never copied.

**Add server** in the top-right corner takes the connection details of another server.

For players outside your local network to connect, forward TCP ports 6112
(the server) and 6601 (the webgate) on your router to the computer running the server.
The server listens on every network interface.

### Login message

Patched clients are shown a login message of the server they connect to.
Set it in **Login message** in the Servers panel.

Check **Always show login message** to show it on every login even to
accounts that accepted it.

## Database

The schema lives in `db/` as numbered migrations. The migrations are built into the executable.
To change the schema, add a file with the next number and list it in `code/OpenTyria/launcher/DbMigrations.h`
and `code/OpenTyria/win32/OpenTyria.rc` (the unit tests fail if one is
missing).

The launcher and `OpenTyria server` also save every log line in the `logs`
table (`logged_at` in UTC, `level`, and `message`). Lines are written in batches
twice a second by a background thread. Lines logged before the database check
passes are saved once it does.

## Licenses

The title font [Marcellus](assets/fonts/Marcellus-OFL.txt) is licensed under the SIL Open Font License.

[Mbed TLS](deps/mbedtls-3.6.0/LICENSE) is dual licensed under the Apache License 2.0 or the GNU General Public License v2.0 or later.

[miniz](deps/miniz-3.0.2/LICENSE) is licensed under the MIT License.
