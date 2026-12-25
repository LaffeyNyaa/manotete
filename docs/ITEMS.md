# Items

- Items exist only while the host's server runs: the committed list, its pending draft, every holder location and every remembered reconnect scene live in memory and are cleared by a server restart. A recording keeps the item outcomes it captured, not the live list.
- Only an admin creates or edits an item, through the admin panel's `Items` window described in [SCREENS.md](SCREENS.md). An item carries an optional image, a required name, an optional description and a location. Two items may share a name; each has its own id.
- An image is normalized before it is offered: anything that is not WebP is converted, and a picture above `100 KiB` is scaled down proportionally until it fits. The file lands in the machine's content-addressed cache under `item/item-<hex>.webp`, so a later edit that keeps the same image reuses the same bytes.
- The server catalogs an uploaded item image with no owner, so it outlives the admin's connection. A joining client downloads every catalogued item image during its loading screen, and the loading sync does not finish while one is missing.

## Locations

- A location is one scene, one unique role, or one player.
- A unique role location is keyed by the role's own id and display name, never by the person playing it, so an item stays on the role when its holder leaves and is visible to whoever plays that role next. An unclaimed unique role can still hold items.
- A player location is keyed by the local player UUID, the nickname and the character name. Ownership therefore follows the same machine and nickname across sessions, while a nickname change starts a new player identity. Character identity is the character name, not the visual configuration behind it.
- Moving an item to a location makes it disappear from the old holder and appear for the new one at once: every client receives the committed list, and the backpack reads only the local character's share of it.

## Creating and editing

- Adding or editing is a two-phase commit. The server broadcasts the draft as pending, every connected client answers once it has the draft's images, and the item is committed only when every online client has confirmed. A client that disconnects is removed from the waiting set, and one that has not answered after `15` seconds is dropped from it, so one stalled connection cannot hold the room hostage while a vanished one never blocks the commit. The admin sees the outcome on the editor's message line.
- Editing a location that nobody currently offers keeps that location as an extra offline row, and saving it unchanged leaves it exactly as it was. Deleting asks for confirmation first and is refused while another draft is pending.
- The location dropdown offers every scene, every unique role whether or not it is claimed, and every connected person and computer player. Observers are not valid holders.

## Actions

- Every action runs on the host's server. The client never invents an item change or a random search result.
- `Show` presents one held item to the actor's current scene: everyone there gets the same system line and the same temporary picture centred in the left half of the screen above the dialogue box, drawn as the picture alone and layered above the sprites and background but under the dialogue box and the HUD buttons. The line names the actor as `nickname (character name)` and appends the description on its own line when one exists.
- `Give` moves one held item to another character in the actor's current scene, never to the actor. The giver sees that the item was handed over and the target sees that it was handed to them; nobody else is told. The target also gets the temporary picture. The target may be a person, a computer player or the holder of a unique role.
- `Drop` moves one held item to the actor's current scene; only the actor sees the line. The dropped item can be picked up there by `Search`.
- `Search` picks one item lying in the actor's current scene at random and moves it to the actor's own location. The actor sees either what was found or that nothing was there. The pick is made on the server, so every client agrees on the result. One player searches at most once every `5` seconds: the client disables its own button meanwhile, and the server enforces the same cooldown independently.
- Item outcomes are room system lines: they fill the dialog and enter the history without a speaker, voice, cooldown or AI annotation, and they block no input. A replay regenerates the same lines in the current language from the recorded fields.

## Backpack

- The play screen's `Backpack` opens a translucent panel over the stage. It lists only the items held by the local character now, with the newest committed list as its only source; observers cannot open it, and a replay has no backpack.
- An item image is drawn as the picture alone on a transparent background: no card face, border, radius or placeholder, so an item without an image draws nothing. Every picture keeps its own width over height ratio instead of stretching, in the thumbnails and in the large picture alike.
- The bottom row shows every held item as a square, contained picture and scrolls sideways. The selection shows in the thumbnail's opacity alone: the selected one is solid, the rest stay translucent, a hover lifts them and a press dims them. The selected item shows a square contained picture on the left, its name and description beside it, and `Show`, `Give` and `Drop` under the picture as one band of three equal-width buttons spanning the picture's width. `Give` opens the transfer window; every action is disabled while the driver cannot act. An empty backpack shows its empty state, and a selection that disappears falls back to the first remaining item.
- Selecting another item fades the painted one out over `0.3` s and the next one in over `0.25` s: the picture, name, description and the three actions fade together, the actions stay disabled until the new item is fully in, and an action always applies to the item on screen.
- The transfer window lists every character in the current scene except the actor, including an unplayed unique role and a computer player, and never an observer. Picking one submits the transfer and closes the window. It is modal: it scrolls when needed, closes on `Escape` or `Cancel`, and takes no input from the backpack underneath.
- `Search` sits immediately left of `Backpack` and submits one search action; the server's line reports the result. Observers and replays hide both buttons.

## Computer players

- A computer player uses the same server-authoritative actions through its own tools, sees the scene's show lines and its own incoming transfers in its English context, and keeps item numbers in that context so it can name one. The tools and their exact wording live in [BOT_PROMPTS.md](BOT_PROMPTS.md).
- Removing a computer player that holds a unique role leaves the items on that role. Removing one that plays an ordinary character drops its items into the scene it stood in.

## Recording

- A recording stores each item outcome as the server broadcast it, plus every referenced image under `assets/item/`. A replay applies the events in order and draws the same system lines and picture; it does not rebuild a backpack or offer item actions. The package and version details live in [RECORDING.md](RECORDING.md).
