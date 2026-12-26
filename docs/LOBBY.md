# Lobby

- The lobby is everything between the main menu and the play screen: starting a room, browsing a room before joining it, and character selection where a player becomes a member. Admission, joining, membership, identity, admin and global-music rules live here; the screens showing them are described in [SCREENS.md](SCREENS.md).

## Room lifecycle

- Creating a new game starts a server on the host's machine and joins it over local loopback, so the host is also a client. From the moment the server listens until the host's client reaches character selection, the server accepts only the host's local connection and refuses remote players with `The host has not entered the room yet`; the join screen shows that reason instead of a connection failure, and the player may try again later.
- The room opens the instant the host arrives on character selection, where the host's start flow lands once its loading screen finishes, and stays open until it closes. A headless `--map` room has no character-selection screen or local client, so it opens as soon as the room is ready and the server starts serving ([COMMAND_LINE.md](COMMAND_LINE.md)).
- The room closes when the host leaves for the main menu from character selection, the loading screen or a play screen, and when a headless server shuts down; in both cases the server tells every connected player why before dropping them, so nobody sees a bare lost connection.
- A player who leaves the server by closing the window or returning to the main menu (not by the host closing the room) disconnects at once: the client sends a graceful ENet disconnect, the server removes the member on its next poll, and others see `<nickname> disconnected`. A peer that stops answering the `5` s heartbeat for `15` s is dropped the same way, so a vanished client never keeps its slot, queued file bytes or connection buffers alive.

## Joining a room

- Joining a saved server on the join screen connects this machine and shows its preview: thumbnail, room name, map name and people/capacity, with `Enter` and `Cancel`. The client is connected but not a member, so the room does not count it and it has no role; a player who cannot connect or whose room is still closed sees the reason here instead of an empty preview.
- The preview's count is the people already in the room, never including the viewer; a room only waiting for its host reads `1/13`. Room-owned presences of unplayed unique roles are not people and stay out of every count; every count shown inside the room includes the player reading it.
- `Enter` opens character selection, and that screen is what joins the room: from the moment it opens the player is a member, appears in the player list and count, and occupies one slot even before choosing a character.
- `Cancel` on the preview leaves without joining, and the failure view's `Back` returns to the server list instead of the main menu; both release the session and refresh the list.
- Capacity is enforced whenever a player becomes a member and at the connection handshake: `Hello` refuses a room that is already full, and a client that connected while a slot was free is still refused at `Join` or at `Enter` when a computer player took the last slot in between. A member-stage refusal is the same `The room is full` reason and returns the player to the main menu so another room can be tried, while a `Hello` refusal shows on the join screen like any other connection failure. Computer players hold slots in the very same count.
- The client's `Hello` carries both the protocol version and the full game version (`MANOTETE_PROJECT_VERSION`). The room checks the protocol version first, then compares the game version strictly; either mismatch rejects the join with `Protocol version mismatch` or `Game version mismatch`, shown on the join screen. The gate is mutually exclusive in both directions — a build older or newer than the room is refused — because the room snapshot, the resource catalog and the cooldown packet travel as variable tag-length-value packets whose shape both sides must agree on. Both versions must match. Version rejections are logged at `WARN` under the same `Player rejected` line so an operator can see stale clients still trying to reach the room; ordinary rejections such as a full room stay at `INFO`.

### Server list

- The join screen keeps the saved servers in this machine's `settings.json` under `lobby_servers`: at most 64, empty on a fresh install, each storing the canonical `host:port` address plus the room name that server last reported. The same list is offered on every launch.
- The list learns each server's state with a lightweight query instead of connecting: the client sends `Query`, the room answers `QueryReply` with its room name, capacity, present player count, protocol version and game version, and drops that probe connection. A probe never joins, never counts as a player and takes no slot; its single round trip measures the latency shown for the row.
- A room answers the query even while it is still closed and being prepared, so a saved room lists before its host has entered it; a room too old to answer the query reads as unreachable. A reply whose protocol version or full game version differs marks the row incompatible, and that row cannot be joined.
- Rows order by reach group — online first, incompatible next, unreachable or pending last — and within the online group by latency ascending; ties and the other groups keep the order the servers were added. A row's name is the room name last reported for it; an unreachable row keeps the last name it reported, and a server whose name was never learned shows its address. A pending or unreachable row shows `--` for its player count and latency, and an incompatible row shows `--` for its player count. A learned room name is persisted when it changes.
- `Add` validates a typed `host[:port]` address, defaulting the port to `13131`, then appends the server, saves the list at once, selects the new row and probes it immediately. `Delete` asks for confirmation, then removes the row and saves. `Refresh` re-probes every saved server, and the screen also refreshes once on opening and again on returning from the preview or failure view; nothing refreshes on a timer. The header's back button returns to the main menu; the list, its dialogs and every status change fade rather than pop. See [SCREENS.md](SCREENS.md).

## Who is in the room

- One list decides who is in the room: every player who has entered it, in one fixed order, with one player name and one role name per player. The server panel and the kick window both draw that list, and the count beside the room name is its length. Do not add a second filter, order or count for one of those windows: changing membership means changing this one list, or the two lists drift apart and someone who has not joined ends up counted.
- A member who has not picked a character yet, and one who is still loading, are listed with role `None`; an observer is listed as `Observer`. A member that has picked a character but has not finished loading still shows `None`: its chosen character only counts as being in the map once the server admits it after its full load, so no list may name it or place it in a scene before then. An unplayed unique role is a room presence, not a person, and is neither listed nor counted.
- Computer players are members of the same list: each holds one slot against the player limit exactly like a joined player, is named `Bot <character>` (`电脑玩家 <角色>` in Chinese), and is counted wherever the list is counted. Their brains run only on the host's server; a room not created with the feature never has any. A kick request targets them by the same player id, and the capacity check counts them, so the server refuses an add once the room is full.
- A computer player never outlives the machine that provides its character. When that peer disconnects, every computer player still waiting for its character is removed through the ordinary removal path, so its slot returns, the room snapshot refreshes and the admin window drops its row; a computer player that already entered keeps playing, since it already holds everything it needs.

## Player identity

- A player is identified by one locally generated UUID plus the nickname used to join. The UUID is created once and kept in this machine's user data, so it is shared by every room this machine joins; changing the nickname creates a different player identity. Item ownership and the remembered reconnect scene are keyed by that identity together with the character name, so a reconnect with the same nickname and character returns to the scene the player last left, while a new nickname starts fresh. A unique role is different: an item located on it belongs to the role, not the person playing it, and remains visible to whoever plays that role next. See [ITEMS.md](ITEMS.md).

## Admin

- Admin login compares the typed password with the server's configured admin password and succeeds only when that configured password is not empty, so a room without one cannot be entered by submitting an empty field; the admin buttons stay disabled until a login succeeds.
- Only a peer that logged in as admin may kick; the kick request is ignored for itself and for an unknown player. The same login covers the computer players window and the play-script window: an admin on any machine may add or kick a computer player, or add a script from their own library, remove a room script and start or stop a playback, and the host's server answers with the outcome, because the brains never leave the host and the server holds the room's prepared files and playback timing.

## Role availability

- With host-supplied characters, which unique roles are still free is room state: when a player takes or releases one, every player standing on the character-selection screen sees that card become disabled or available again without leaving and re-entering the screen.

## Global music

- The host's server owns the room's global music: it holds the playlist and the index of the track playing now, and advances the index when that track ends, including in a room with no local client. It never publishes a playback position.
- Clients play the index they were given and loop that track until the next index arrives; a player who joins later receives the current index with the room state and lands on the same track. The host's own client follows the index like every other client instead of driving it.
- The host measures the chosen track's length on a worker before starting that track's clock, so a track gets the length its own file defines and the switch to the next one waits until it really ended. A playlist entry whose file is missing is skipped when choosing and advancing, and a room with no playable global track looks again every `250` ms, because it opens before its map has arrived.
- A track keeps its relative path, so a map that loads before its music resources are published resolves those paths again as each file arrives instead of treating the empty path from load time as permanent. This lets a headless room and a late joiner start music that was still unpublished when the map loaded. A scene's own music still wins while it plays, on every client.
- While a script playback runs, that script's music takes the same global index: the server publishes the script's track index for each line and resumes the room playlist when the playback ends, so clients still follow only published indices and keep their own progress. See [PLAY_SCRIPT.md](PLAY_SCRIPT.md).

## Losing the room

- Once the room is gone, every player who had entered it — on character selection, loading or playing — drops out at once and returns to the main menu, and the reason is shown there in a dialog that fades in and out: the host closed the room, the server was shut down, or an admin kicked that player. Nothing of the room survives the disconnect: its player list, resources and music are unloaded, and the main menu returns to its own recording backdrop.

## Menu backdrop

- Opening the New Game or Join Game screens without a running session leaves the menu backdrop untouched — it is neither stopped nor stripped of its loaded textures — so returning to the menu never shows a half-reloaded background. A session that was connected or previewing but never entered the game releases only its own voices and its room thumbnail, whether it ends by the player leaving the join screen or character selection, or by the room closing there, so the backdrop keeps its audio and textures.
