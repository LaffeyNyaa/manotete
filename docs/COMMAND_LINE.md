# Command line

- The desktop build ships one executable: with no arguments it runs the game with a window, while `--import` and `--map` run it headless, without creating a window, renderer, interface, audio device or inference module. On Windows the executable is a windowed one, so its lines reach a terminal only when it was started from one; see [WINDOWS_CONSOLE.md](WINDOWS_CONSOLE.md).
- Both headless modes read the options saved on that machine and never write them back. Every line, including every refusal, goes through the logging module in the game's current language, and the process then reports one of the four codes under [Exit codes](#exit-codes).
- Arguments are read left to right, and a launch mode takes the argument after it as its value. `--import` and `--map` cannot be combined; a second launch mode, a missing value or any other argument logs one localized `ERROR` naming the accepted arguments and exits with `3`. A value that begins with `--` counts as missing, so the next option is never taken as a value.

## `--no-cache`

- Windowed only: clears the shader and font caches (`cache/shaders` and `cache/fonts` under the preferences directory) before the first compile and font bake, so both are rebuilt and stored again, as [RENDERING.md](RENDERING.md) describes. Other cached data, such as downloaded resources, is kept. A headless run accepts it and has nothing to clear.

## `--import <file>`

- Imports one package into the user data directory and exits. The package's own `manifest.json` decides what it is, so the file name and extension do not matter: a character package lands in `characters/<name>/` and a map package in `maps/<name>/`, exactly like an import started from the editor. Nothing is overwritten: a package whose name is already in use is refused, as in the editor.
- A missing file, a package that cannot be read or understood, a refused package and a user data directory that cannot be opened each log one localized `ERROR` naming the reason and exit with `1`; a successful import logs `INFO` with the package's display name and exits with `0`.

## `--map <map name>`

- Creates the room described by the new-game options saved on that machine and serves it without joining it as a client: the room has no local player, nothing is drawn, and speech synthesis, auto translation and chat moderation all run on this machine. The map is matched against every map's display name, compared like a name (trimmed, ASCII case-insensitive); a query matching no name is tried as an id. Several maps sharing a name resolve to the one whose id equals the argument, otherwise the first by id, and log that choice as a `WARN`.
- The saved new-game options supply the room: the room name (an empty one falls back to the map's name, logged as a `WARN`), the capacity, the admin password, the port, whether the host supplies the role list, and the prepared roles. Computer players follow the saved new-game options too: whether bots are enabled, plus their provider, model and resolved API key, come from the saved settings. Their brains run in the headless host's server, they hold capacity slots like joined players, and an admin connected to the room may add, watch and kick them during the run.
- The room starts only when the map exists, has at least one scene, its files can be read, and the saved port is between `1` and `65535` and can be bound; each refusal logs one localized `ERROR` and exits with `1`.
- Once the room is up one `INFO` names the room, the map and the port, and the run keeps serving until Ctrl+C, Ctrl+Break, closing the terminal or a quit event. It then stops its voice worker, closes the log and exits with `2` when a console control event stopped it, otherwise with `1` when the session reported a failure and `0` when nothing failed.
- A headless run loads no inference module, so speech always uses its configured online service and auto translation can only use its configured online backend; a stage enabled in the options whose online configuration is incomplete is disabled with a `WARN`, never rerouted to local inference.

## Exit codes

- `0`: the accepted mode finished, or the `--map` server stopped without reporting a failure.
- `1`: the run failed, including a package that `--import` could not take and a `--map` room that could not be opened.
- `2`: the `--map` server was serving when a console control event stopped it, so a supervisor that stopped the run is told apart from one that finished.
- `3`: the command line was refused before any mode started, so nothing ran.
