# Lobby

- The lobby is everything between the main menu and the play screen: starting a room, browsing a room before joining it, and the character-selection screen where a player becomes a room member. Admission, joining and membership rules live here; the screens that show them are described in [SCREENS.md](SCREENS.md).

## Room lifecycle

- Creating a new game starts a server on the host's machine and joins it from a client over local loopback, so the player who created the room is also a client of it.
- A new room is closed while it is prepared: from the moment its server listens until the host's own client reaches the character-selection screen, the server accepts only loopback connections. A remote player connecting during that window is refused with `The host has not entered the room yet` instead of a connection failure, and may try again later.
- The room opens at the instant the host's client arrives on the character-selection screen, which is where the host's start flow lands once its loading screen finishes. From then on remote players are admitted until the room closes.
- A room served by the headless `--map` mode has no character-selection screen and no local client: it opens as soon as the room is ready and the server starts serving. See [COMMAND_LINE.md](COMMAND_LINE.md).
- The room closes when the host leaves it for the main menu — from the character-selection screen, the loading screen or a play screen — and when a headless server shuts down. In both cases the server tells every connected player why the room goes away before it drops their connection, so nobody is left with a bare lost connection.
- A player who leaves the server — by closing the window or returning to the main menu, rather than the host closing the room — drops its connection at once: the client sends a graceful ENet disconnect, the server removes the member on its next poll instead of waiting for the peer timeout, and the other players see `<nickname> disconnected`. A peer that stops answering the server's `5` s heartbeat for `15` s is dropped the same way, so a vanished client never keeps its slot, queued file bytes or connection buffers alive.

## Joining a room

- Joining a saved server on the join screen connects this machine to a room and shows its preview: the room's thumbnail, room name, map name and people/capacity, with `Enter` and `Cancel`. The client is connected but not a member: nothing in the room counts it yet, and it has no role.
- The preview's count is how many people are already in the room, so it never includes the viewer; a room only waiting for its host reads `1/13`. Room-owned presences of unplayed unique roles are not people and stay out of every count.
- `Enter` opens the character-selection screen, and that screen is what joins the room: the player is a member from the moment it opens, appears in the player list and the count, and occupies one slot, even though a character has not been chosen yet.
- Capacity is enforced at every point a player becomes a member, and at the connection handshake itself: `Hello` refuses a room that is already full, and a client that connected while a slot was free is still refused at `Join` or at `Enter` when a computer player took the last slot in between. A member-stage refusal is the same `The room is full` reason and returns the player to the main menu so another room can be tried, while a `Hello` refusal shows on the join screen like any other connection failure. Computer players hold slots in the very same count.
- `Cancel` on the preview leaves without joining.
- The client's Hello carries both the protocol version and the full game version (`MANOTETE_PROJECT_VERSION`). The room checks the protocol version first, then compares the game version strictly; either mismatch rejects the join with `Protocol version mismatch` or `Game version mismatch`, shown on the join screen. Both must match to enter.
- The gate is mutually exclusive in both directions: a build older than the room and a build newer than it are each refused, because the room's bulk messages — the room snapshot, the resource catalog and the cooldown packet — travel as variable tag-length-value packets whose shape both sides must agree on. A version or game-version rejection is logged at `WARN` under the same `Player rejected` line so an operator can see stale clients still trying to reach the room; ordinary rejections such as a full room stay at `INFO`.
- A player who cannot connect, or whose room is still closed because the host has not entered it, sees the reason on the join screen instead of an empty preview.

### Server list

- The join screen keeps in this machine's `settings.json`, under `lobby_servers`, the servers the player saved: at most 64, empty on a fresh install, and each storing the canonical `host:port` address plus the room name that server last reported. The same list is offered on every launch.
- The list learns each server's state with a lightweight query instead of connecting to it: the client sends `Query`, the room answers `QueryReply` with its room name, capacity, present player count, protocol version and game version, and drops that probe connection. A probe never joins the room, never counts as a player and takes no slot, and its single round trip measures the latency shown for the row.
- A room answers the query even while it is still closed and being prepared, so a saved room lists before its host has entered it; a room too old to answer the query reads as unreachable. A reply whose protocol version or full game version differs marks the row incompatible, and that row cannot be joined.
- Rows order by latency ascending while a server is online; incompatible rows come next and unreachable or pending rows last, each group keeping the order the servers were added. A row's name is the room name last reported for it; an unreachable row keeps the last name it reported, and a server whose name was never learned shows its address. A pending or unreachable row shows `--` for its player count and latency, and an incompatible row shows `--` for its player count.
- `Add` validates a typed `host[:port]` address, defaulting the port to `13131`, then appends the server, saves the list at once, selects the new row and probes it immediately. `Delete` asks for confirmation, then removes the row and saves the list. `Refresh` re-probes every saved server, and the screen also refreshes once when it opens and again when it returns from the preview or failure view; nothing refreshes on a timer.
- The preview's `Cancel` and the failure view's `Back` return to the server list instead of the main menu, releasing the session and refreshing the list; the page header's back button still returns to the main menu. The list, its dialogs and every status change fade rather than pop. See [SCREENS.md](SCREENS.md).

## Who is in the room

- One list decides who is in the room: every player who has entered it, in one fixed order, with one player name and one role name per player. The server panel and the kick window both draw that list, and the count beside the room name is its length. Do not add a second filter, order or count for one of those windows: changing membership means changing this one list, or the two lists drift apart and someone who has not joined ends up counted.
- A member who has not picked a character yet, and one who is still loading, are listed with role `None`; an observer is listed as `Observer`. A member that has picked a character but has not finished loading still shows `None`: its chosen character only counts as being in the map once the server admits it after its full load, so no list may name it or place it in a scene before then. An unplayed unique role is a room presence, not a person, and is neither listed nor counted.
- The preview card is the only count that leaves the viewer out, because the viewer is not a member yet; every count shown inside the room includes the player reading it.
- Computer players are members of the same list: each holds one slot against the room's player limit exactly like a joined player, is named `Bot <character>` (`电脑玩家 <角色>` in Chinese), and is counted wherever the list is counted. Their brains run only on the host's server; a room not created with the feature never has any. A kick request targets them by the same player id, and the room's capacity check counts them, so the server refuses an add once the room is full.
- A computer player never outlives the machine that provides its character. When that peer disconnects, every computer player still waiting for its character is removed through the ordinary removal path, so its slot returns, the room snapshot refreshes and the admin window drops its row; a computer player that already entered keeps playing, since it already holds everything it needs.

## Player identity

- A player is identified by one locally generated UUID plus the nickname used to join. The UUID is created once and kept in this machine's user data, so it is shared by every room this machine joins; changing the nickname creates a different player identity. Item ownership and the remembered reconnect scene are keyed by that identity together with the character name, so a reconnect with the same nickname and character returns to the scene the player last left, while a new nickname starts fresh.
- A unique role is different: an item located on it belongs to the role, not to the person playing it, and remains visible to whoever plays that role next. See [ITEMS.md](ITEMS.md).

## Admin

- Admin login compares the typed password with the server's configured admin password and succeeds only when that configured password is not empty, so a room without one cannot be entered by submitting an empty field; the admin buttons stay disabled until a login succeeds.
- Only a peer that logged in as admin may kick; the kick request is ignored for itself and for an unknown player. The same right covers the computer players window: an admin on any machine may add or kick a computer player, and the host's server answers with the outcome, because the brains themselves never leave the host.
- The same login covers the play-script window: an admin on any machine may add a script from their own library, remove a room script, or start and stop a playback, while the host's server holds the room's prepared files and playback timing.

## Role availability

- With host-supplied characters, which unique roles are still free is room state: when a player takes or releases one, every player standing on the character-selection screen sees that card become disabled or available again without leaving and re-entering the screen.

## Global music

- The host's server owns the room's global music: it holds the playlist and the index of the track playing now, and advances the index when that track ends, including in a room with no local client. It never publishes a playback position.
- Clients play the index they were given and loop that track until the next index arrives; a player who joins later receives the current index with the room state and lands on the same track. The host's own client follows the index like every other client instead of driving it.
- The host measures the chosen track's length on a worker before starting that track's clock, so a track gets the length its own file defines and the switch to the next one waits until it really ended. A playlist entry whose file is missing is skipped when choosing and advancing, and a room with no playable global track looks again every `250` ms, because it opens before its map has arrived.
- A track keeps its relative path, so a map that loads before its music resources are published resolves those paths again as each file arrives instead of treating the empty path from load time as permanent. This lets a headless room and a late joiner start music that was still unpublished when the map loaded.
- A scene's own music still wins while it plays, on every client.

## Losing the room

- Once the room is gone, every player who had entered it — on character selection, loading or playing — drops out at once and returns to the main menu, and the reason is shown there in a dialog that fades in and out: the host closed the room, the server was shut down, or an admin kicked that player.
- While a script playback runs, that script's music takes the same global index: the server publishes the script's track index for each line and resumes the room playlist when the playback ends, so clients still follow only published indices and keep their own progress. See [PLAY_SCRIPT.md](PLAY_SCRIPT.md).
- Nothing of the room survives the disconnect: its player list, resources and music are unloaded, and the main menu returns to its own recording backdrop.
- Opening the New Game or Join Game screens without a running session leaves the menu backdrop untouched — it is neither stopped nor stripped of its loaded textures — so returning to the menu never shows a half-reloaded background. A session that was connected or previewing but never entered the game releases only its own voices and its room thumbnail, whether it ends by the player leaving the join screen or character selection, or by the room closing there, so the backdrop keeps its audio and textures.
