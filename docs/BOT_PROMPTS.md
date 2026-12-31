# Bot prompts

This document describes the prompt structure of the computer players (bots): what
the host's brain sends to the online chat model on every call, in what format,
and when a call happens. The code is the single source of truth:
`game/src/net/bot_brain.c` builds the static parts (system prompt, situational
prompt and tool definitions) and folds entries; `server_bot_brain*.c` drive
calls, context preparation and reply application; `bot_context_trim.c` and
`bot_reply_transcript.c` handle retention and compression; and
`game/src/net/server_bots_speech.c` schedules the triggers. Keep this document
in sync when those change.

## One call

Every call is one non-streaming OpenAI-compatible POST:
`mano_chat_client_complete` reads the whole
answer before it returns. The request body carries `model` and `messages`, an
always explicit `enable_thinking`, `thinking_budget` only when it is greater
than zero, and `tools` when the round offers any. `tools` is a separate
top-level request-body array of function definitions
(`{"type":"function","function":{"name":"...","description":"...","parameters":{...}}}`),
never an entry in `messages`. The request carries neither `stream` nor
`stream_options`, because a provider rejects a `stream_options` object once
`stream` is false. The messages of one call are:

- a `system` message: the standing instruction plus the character's gender,
  the persona, and the world background when the map carries one,
- a `user` message bundling everything the bot experienced since its last
  call: the heard utterances, the observed events, the not-spoken and
  moderation-refused notices, and the situational prompt of this round, one
  line per entry joined by newlines (a single entry yields that line alone).

The answer is read from `choices[0].message` — `content`,
`reasoning_content` (or `reasoning`) and `tool_calls` — while
`choices[0].finish_reason` names why it ended, and the token accounting in the
admin window comes from the response's `usage`, never from a local count.
Because a non-streaming provider sends nothing until the whole message is
generated, the HTTP layer turns its low-speed watchdog off and bounds the call
with a 10-minute total timeout (`CHAT_TIMEOUT_MS = 600000`) instead, and caps
the response body at 8 MiB. Thinking is always requested under one fixed
budget (`enable_thinking: true`, budget `32000`; `qwen4-max` alone rejects an
explicit budget, so it receives only the enable flag and gets the provider
default). A response whose `content` and `tool_calls` are both empty is an
error rather than a silent turn: the round counts as a failed call with a
`WARN` naming the bot and the `finish_reason` in the message, and the
heartbeat tries again. When the reported prompt passes 100 000 tokens the next
call is a compression call instead (see below).

## System prompt

`bot_system_prompt(character_name, persona, gender, background = {})` builds:

```text
You are a character in the game world, and you play <character_name>. You are
<female|male|other>. Your replies are treated directly as your speech; you
cannot speak while the speech cooldown is active. Your speech is perceived by
everyone in the current scene as text. When the room synthesizes voices,
everyone in the current scene hears it too, and the sound carries to everyone
within earshot in nearby scenes. You can call tools regardless of the speech
cooldown. Your speech is spoken dialogue only: never narrate facial
expressions, gestures, actions or inner thoughts, and never put anything in
parentheses or brackets; say everything out loud as plain spoken sentences.
Say exactly one sentence per reply; you will be prompted again after each
delivered utterance, so continue longer thoughts over your following replies.
Never speak to yourself: you never answer or continue your own utterances, and
you only speak when somebody else can perceive you.

Your persona is as follows:

---
<persona>
---
```

The gender is the played character's `Gender` field, written as one fixed
English word — `female`, `male`, or `other` — so the prompt stays English
whatever the room's interface language is. `<persona>` is the character's
persona field (`persona` in `character.json`; the editor's `Persona` label,
`人设`, in Chinese). A character that never saved a persona yields an empty
section; fill the field for meaningful behavior.

When the map carries a background setup, the same prompt ends with one more
section after the persona, built the same way:

```text

The world background is as follows:

---
<background>
---
```

An empty background adds nothing at all, so maps without one keep the exact
same prompt bytes and the provider prefix cache survives unchanged.

## Situational prompt

Every round ends its bundled user message with one fresh situational line,
built by `bot_situational_prompt(const bot_situation &)`. A `bot_situation`
bundles everything the bot knows of the room and of itself right now:
`scene_name`, the gender-labelled `present_names`, the `adjacent_names` it may
walk to, `nearby_listeners`, the `expression` it currently shows, the delivery
`tone` it carries, the `held_items` it owns, the `floor_items` lying in its
current scene, and its `memo`. The line starts with the scene and its company,
then appends one line per optional fact:

```text
Current scene: <scene>. Present here: <name>, <name>.
Adjacent scenes: <scene>, <scene>.
Your current expression: <expression>.
Your current delivery tone: <tone>.
Items you hold: #<id> <name> - <description>, #<id> <name> - <description>.
Items on the floor here: #<id> <name> - <description>, #<id> <name>.
Your memo: <memo>. This note is yours alone: nobody else can see it, and it stays
until you change it.
```

An optional line appears only when it carries something: no adjacent scene, no
expression, the default tone, no held or floor items and an empty memo each add
no line, so such a bot keeps byte-identical prompts. The item lists are rebuilt
from the authoritative item state on every call and never pushed as change
entries, so an item picked up, shown, given or dropped appears in the next
call's list without duplicating lines in the context. Each entry is `#<id>
<name>` plus ` - <description>` when present, pairing the numeric id the item
tools take with the name and description the model reasons about; a
description's line breaks and tabs fold to one space, and an item without a
description ends at its name. A unique-role item belongs to the bot playing
that role, while a player item belongs to the bot's server-owned identity.

With nobody perceiving the bot in its scene the company sentence reads
`Nobody is in this scene, but people nearby can hear you.` when the room
synthesizes voices and someone in another scene is within earshot, and
`You are alone.` otherwise.

The present list names exactly the others who can perceive the bot where it
stands: players whose character is in that scene and in the game, and other
bots there. It excludes the calling bot itself, observers, players who have not
entered the game, and unplayed unique roles, because none of them can perceive
an utterance. A player's entry uses their character name, or their nickname
before they picked one; another bot's entry uses its character name as well,
with no localized bots label prefixed to it, and a held unique role is named
through the player holding it. Every entry carries its gender word in
parentheses, e.g. `Present here: 橘雪莉 (female), 樱羽艾玛 (female).`, so the
model can address each character correctly. A peer's gender comes from the
character it plays, another bot's from its own character, and `other` is the
fallback when one is not loaded.

The adjacent scenes, the expression and the tone ride on this per-round line
instead of the system prompt or the tool list for two reasons: the bytes the
provider caches (the persona prefix and the fixed tool descriptions) survive
every change of them, and a rebuilt transcript after a compression cannot drop
what the bot can still see, show and sound like, because this line is rebuilt
from the bot's own state each round. The memo rides here for the same reasons: a
bot writes it with `set_memo`, it survives compression, and an empty note adds
no line at all, so a bot that never used the tool keeps byte-identical prompts.

## Tools

`bot_tools(can_move, expressions, tone_available, presets)` offers, in order:

| Tool                                                                             | Purpose                                                  | Parameters                                                                                |
| -------------------------------------------------------------------------------- | -------------------------------------------------------- | ----------------------------------------------------------------------------------------- |
| `move_to_adjacent_scene`                                                         | Walk to an adjacent scene                                | `scene` (string, required)                                                                |
| `query_path_to_scene`                                                            | List the scenes on the route to any scene                | `scene` (string, required)                                                                |
| `switch_expression`                                                              | Show one of the character's expressions                  | `expression` (string, required)                                                           |
| `speak_preset`                                                                   | Deliver one of the character's own preset lines          | `preset` (string, required, one of the character's preset names)                          |
| `set_delivery_tone`                                                              | Change the tone every later reply is spoken in           | `tone` (string, optional, one of `happy`, `sad`, `angry`, `gentle`, `excited`, `fearful`) |
| `set_memo`                                                                       | Keep one private note every later round reads back       | `memo` (string, optional; empty or omitted clears it)                                     |
| `search_item`                                                                    | Search the current scene for a floor item and pick it up | none                                                                                      |
| `show_item`                                                                      | Show one held item to everyone in the current scene      | `item` (integer, required)                                                                |
| `give_item`                                                                      | Give one held item to a character in the current scene   | `item` (integer, required), `target` (string, required, character name)                   |
| `drop_item`                                                                      | Drop one held item on the current scene floor            | `item` (integer, required)                                                                |
| `do_nothing`                                                                     | Stay put, keep the expression, say nothing               | none                                                                                      |
| `move_to_adjacent_scene` disappears when the bot's scene has no neighbour,       |
| `switch_expression` when the character has no expressions, `speak_preset` when   |
| the character owns no preset lines, and `set_delivery_tone` when the room's      |
| speech pipeline cannot deliver a tone, because a tool the model can never        |
| satisfy only wastes the round. `query_path_to_scene`, `set_memo`, the four item  |
| tools (`search_item`, `show_item`, `give_item`, `drop_item`) and `do_nothing`    |
| are always offered: the memo is the one thing the room cannot reconstruct after  |
| summarization, and the item tools must act on the held and floor lists in the    |
| situation. The tone tool is offered exactly when `room.voice_tone` is set        |
| (speech synthesis is on and the speech model supports a delivery tone); the tone |
| is sticky until changed again, and calling the tool without `tone` clears it to  |
| the default. The                                                                 |
| descriptions are fixed English strings; `switch_expression` appends              |
| `Available expressions: <a>, <b>, ...`, `set_delivery_tone` appends              |
| `Available tones: happy, sad, angry, gentle, excited, fearful` and               |
| `speak_preset` appends `Available presets: <a>, <b>, ...`, listing the           |
| character's own preset names in the order the character editor lists them.       |
| `move_to_adjacent_scene` alone names no scene: its description is one fixed      |
| sentence, `Walk from the scene you are in to a scene adjacent to it. The         |
| adjacent scenes are listed in your current situation.`, because the adjacent     |
| names are the situational line's job and changing the tool bytes on every move   |
| would cost the provider its cached prefix. The JSON schemas verbatim:            |

```json
{"type":"object","properties":{"scene":{"type":"string","description":"The name of the adjacent scene to walk to"}},"required":["scene"]}
{"type":"object","properties":{"scene":{"type":"string","description":"The name of the scene to find a path to"}},"required":["scene"]}
{"type":"object","properties":{"expression":{"type":"string","description":"The name of the expression to show"}},"required":["expression"]}
{"type":"object","properties":{"preset":{"type":"string","description":"The name of the preset line to speak"}},"required":["preset"]}
{"type":"object","properties":{"tone":{"type":"string","enum":["happy","sad","angry","gentle","excited","fearful"],"description":"The delivery tone for all your later replies; omit it to clear the tone"}}}
{"type":"object","properties":{"memo":{"type":"string","description":"The whole note to keep from now on; empty or omitted clears it"}}}
{"type":"object","properties":{}}
{"type":"object","properties":{"item":{"type":"integer","description":"The numeric id of the item, as shown after # in your item list"}},"required":["item"]}
{"type":"object","properties":{"item":{"type":"integer","description":"The numeric id of the item, as shown after # in your item list"},"target":{"type":"string","description":"The character name of the person to give the item to"}},"required":["item","target"]}
{"type":"object","properties":{"item":{"type":"integer","description":"The numeric id of the item, as shown after # in your item list"}},"required":["item"]}
{"type":"object","properties":{}}
```

A reply may carry several tool calls at once; they compose (a move plus an
expression switch both apply). Scene names resolve folded, so casing never
matters, and a move is checked against the scene the bot stood in when it
replied.

Preset names match exactly, like expression names, and a reply may call
`speak_preset` more than once: only the last call of the round delivers a line,
because a bot utters one sentence at a time, and an earlier one is rewritten to say a
later preset took its place. A memo call likewise keeps only the last note of the
round, and a note past 4000 bytes is cut at a code-point boundary with a result
saying so.

## Context entries become provider messages

Folding happens when a call is prepared and when a finished call is applied:
the brain copies every context entry the transcript does not hold yet, in
ordinal order (`bot_fold_entries`). All user-bound entries since the last
fold bundle into one `user` message, one line per entry joined by newlines,
empty lines skipped; a single entry yields that line as the whole content:

| Entry kind                                                                             | Line in the bundled user message                                                                        |
| -------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------- |
| `Heard`                                                                                | `<character name>: <text>` — the speaker prefix lets the bot tell who said what                         |
| `Situational`                                                                          | verbatim                                                                                                |
| `Observed`                                                                             | verbatim — the fixed English sentence of a join, leave, move or broadcast, named by character name      |
| `Notice` (nobody)                                                                      | `Your utterance was not spoken: nobody can hear it.`                                                    |
| `Notice` (refused)                                                                     | `Your utterance was refused by the room's moderation and was not spoken.`                               |
| `Notice` (other)                                                                       | not folded — admin-window only                                                                          |
| `ToolCall` / `ToolResult`                                                              | not folded here — the brain appends the real provider messages itself when a call completes             |
| `Reply`                                                                                | `assistant`, content verbatim — in practice the call finish appends replies directly                    |
| The observed lines are fixed English and name their actor by bare character            |
| name, the same name its heard line carries, so one character reads alike               |
| whatever the room's interface language is: `<name> joined the room.`,                  |
| `<name> left the room.`, `<name> moved to <scene>.` and                                |
| `Administration broadcast: <text>`. The localized bots label survives only             |
| where a person sees it — the admin window's roster nickname and the log lines          |
| (`电脑玩家 <character>` or `Bot <character>`) — never in what the model reads.         |
| The real provider traffic of a finished call is appended directly: the                 |
| `assistant` message (content plus `tool_calls`), then one `tool` message per           |
| call, carrying the call id and one feedback line each. The assistant content is the    |
| line the room really spoke rather than whatever the model first wrote, so the          |
| transcript never remembers an utterance nobody heard:                                  |
| Tool call outcome                                                                      | Feedback line                                                                                           |
| -------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------- |
| Move accepted                                                                          | `You moved to <scene>.`                                                                                 |
| Move to a non-adjacent scene                                                           | `That scene is not adjacent to you.`                                                                    |
| Unknown scene name                                                                     | `Unknown scene.`                                                                                        |
| Path query, already there                                                              | `You are already in <scene>.`                                                                           |
| Path query, reachable                                                                  | `The path is: <scene>, <scene>, ...`                                                                    |
| Path query, unreachable                                                                | `No path leads to <scene>.`                                                                             |
| Expression accepted                                                                    | `Your expression is now <expression>.`                                                                  |
| Unknown expression                                                                     | `Unknown expression.`                                                                                   |
| Preset spoken                                                                          | `You spoke the preset <name>.`                                                                          |
| Preset of an earlier call                                                              | `A later call spoke another preset instead.`                                                            |
| Unknown preset                                                                         | `Unknown preset.`                                                                                       |
| Memo saved                                                                             | `Memo saved.`                                                                                           |
| Memo longer than the room                                                              | `Memo saved. Your note was longer than the room allows, so only its beginning was kept.`                |
| Memo cleared                                                                           | `Memo cleared.`                                                                                         |
| Tone accepted                                                                          | `Tone set to <tone>.`                                                                                   |
| Tone cleared                                                                           | `Tone cleared.`                                                                                         |
| Unknown tone                                                                           | `Unknown tone. Available tones: happy, sad, angry, gentle, excited, fearful.`                           |
| Item search found item                                                                 | `You found #<id> <name> - <description>.`                                                               |
| Item search found nothing                                                              | `You found nothing.`                                                                                    |
| Item search inside cooldown                                                            | `You searched too recently. Wait a few seconds before searching again.`                                 |
| Item shown                                                                             | `You showed #<id> <name> - <description>.`                                                              |
| Item given                                                                             | `You gave #<id> <name> - <description> to <target>.`                                                    |
| Item dropped                                                                           | `You dropped #<id> <name> - <description> here.`                                                        |
| Invalid or missing item id                                                             | `The call did not include a valid item id. Use the number after # in your item list.`                   |
| Missing give target                                                                    | `The call did not name a character to give the item to.`                                                |
| Unknown item id                                                                        | `No item has that id. Check the item lists in your current situation.`                                  |
| Item not held                                                                          | `You do not hold that item. Check the items you hold in your current situation.`                        |
| Give target not found                                                                  | `No one in this scene has that character name. Check the present characters in your current situation.` |
| Give target is self                                                                    | `You cannot give an item to yourself.`                                                                  |
| Other item failure                                                                     | `The item action could not be completed. Try again.`                                                    |
| `do_nothing`                                                                           | `You do nothing.`                                                                                       |
| Unknown tool                                                                           | `Unknown tool.`                                                                                         |
| Item tools execute against the authoritative `mano_server_handle_item_action` with the |
| bot's own player id, so the server validates ownership, the current scene and          |
| the give target; a give target may be a current-scene player, another bot, or an       |
| unclaimed unique role, and occupied unique roles stay unavailable. Item actions        |
| are not speech, so they ignore the scene cooldown, moderation and voice                |
| pipeline, and every failure above is retryable feedback rather than a refusal.         |
| A failed call changes nothing and is safe for the model to correct on its next         |
| round.                                                                                 |
| A search carries a per-bot cooldown of 5 s: the room records when the bot may          |
| search again and refuses an earlier call without touching the item state, and          |
| the brain reports that refusal as `You searched too recently. Wait a few               |
| seconds before searching again.` so the model waits instead of mistaking a             |
| silent drop for an empty scene. A person's search obeys the same cooldown, but         |
| the room drops it silently rather than answering it.                                   |
| When a bot takes over a host-provided unique role, the role's retained history         |
| enters the context as `Heard` entries (one per line, speaker prefixed), so the         |
| bot continues the conversation the role left off. The AI annotation the                |
| history panel draws — text only, or text and voice — is screen-only: a retained        |
| or heard line keeps the bare utterance and enters the context without any              |
| annotation.                                                                            |
| The admin window reads the same tool traffic in its own language: every tool           |
| call and result becomes an entry rendered through the `botsToolCall*` and              |
| `botsToolResult*` keys, naming the scene, expression, tone, preset, memo,              |
| item id or item label the call was about, so the window's language never leaks         |
| into the model-facing English lines above. A tone row draws the localized tone         |
| label the play screen's tone picker also uses, and omitting the tone shows the         |
| default label. A result without its parallel kind falls back to the raw English        |
| line.                                                                                  |

## Context retention

The room's context is also the admin window's conversation, and it must not
grow forever now that the provider transcript already holds every folded line.
After each fold the brain drops the oldest entries it has already folded until
the retained copy fits 512 KiB, counting each entry object plus its speaker and
text bytes. Entries not folded yet are never dropped by that trim — they are the
next fold's input, so an unfolded bundle that alone exceeds the cap still
survives whole and folds on the next call — and the cap therefore never changes
what the model reads. The provider transcript keeps the whole folded conversation
until a compression replaces it.

A script playback is the one stretch that pushes entries without ever folding:
it feeds a heard line per beat and calls nothing until it ends. The unfolded tail
therefore keeps a ceiling of its own, a quarter of the retention cap. Reaching that
ceiling never discards a line the model has not read yet: the tail is folded into the
provider transcript first, so the lines stay inside the conversation the next call
sends and remain available to the compression over the 100K threshold, and the trim
that follows drops only entries the transcript already holds. A tail that ends in the
middle of a reply's own tool traffic waits instead, because a fold there would splice
a user message between an assistant call and its tool results; the finish that closes
the round folds it instead. A room that plays a story longer than the ceiling therefore
sees its computer players prompted from the story's recent part, summarized by the
compression once the conversation passes the threshold, and the next call's bundle
stays a promptable size instead of one enormous message.

The admin window reads that same retained copy: a history request carries
`20` lines per page (`MANO_SESSION_BOT_HISTORY_PAGE`), and the window stacks pages behind
its `View more` control; a page that starts below the oldest retained ordinal
comes back empty after trimming, while a fresh window still loads the newest
retained page. The client's own live conversation log keeps at most the newest
`2000` lines (`MANO_SESSION_BOT_LOG_LIMIT`), dropping the oldest as new ones arrive, and
removes a bot's lines when that bot is removed.

## How a reply applies

The reply's text is settled before a single message or entry is written, because the
transcript must remember exactly what the room broadcast. Three rules decide it:

- a thinking model sometimes publishes its own reasoning as the answer, so the body is
  scrubbed of its thinking tags first; a body the scrub leaves empty says nothing and
  logs one `WARN` naming the bot;
- a `speak_preset` the round delivered replaces whatever text stood beside it, because
  the character wrote that line itself and the model may only choose which of its own
  lines to say;
- a body that is not valid UTF-8 is refused whole, and a line longer than the room's
  fixed-length chat field is cut at a code-point boundary, because a client would
  otherwise render the split code point as garbage. The refusal logs one `WARN`
  carrying the valid beginning of the line.

A finished normal call then applies its actions in a fixed order:

0. the item tool calls execute against the authoritative item state and replace
   their placeholder results with the real outcome before the tool traffic is
   written, so the assistant message, tool results and admin entries all name
   what actually happened; item actions are not speech and never touch the
   cooldown, moderation or voice pipeline;
1. the tone change and the expression switch land at once, so the reply's own
   utterance already speaks in the new tone — neither waits for the pipeline;
2. the utterance publishes through the room's chat pipeline (moderation,
   cooldown and synthesis). When nobody can perceive the utterance — with
   synthesis on, a listener within earshot in another scene counts; without it,
   only the bot's own scene does — it is not spoken and the not-spoken notice
   enters the context instead;
   A delivered preset speaks its own recorded voice directly, skipping synthesis,
   translation and the generated-content annotation, exactly as a person's preset
   utterance does; a preset without a recorded voice, and every line the model wrote,
   go through the ordinary synthesis path.
3. a move the reply asked for defers: it applies once the utterance's voice has
   actually finished playing on the clients, or at once on the next tick when
   nothing was published, so a walk never cuts the bot's own speech off.

A reply the scene's cooldown refuses takes a different path: the room drops the
utterance without broadcasting it, without starting any audio, and without
telling the bot or anybody else, so the model never gets a line that would only
make it repeat itself. The finish then drops the assistant message from the
provider transcript, keeping its `tool_calls` when the round had any so the
tool messages that followed remain valid, and drops the `Reply` context entry
it just pushed. The round's tool calls still take effect: the tone, the
expression switch and the move apply exactly as they would have on a delivered
reply. The scene's cooldown still runs its full 5 s from the last published
utterance, and the ordinary heartbeat brings the bot back for another try.

A reply the room's moderation blocks follows that same rollback — the finish
drops the assistant message the same way, keeping its `tool_calls`, and drops
the `Reply` context entry — but unlike the cooldown it leaves a notice that the
fold turns into `Your utterance was refused by the room's moderation and was
not spoken.`, so the model learns its line reached nobody and can say something
else instead of repeating it. The round's tool calls still apply, a refused
utterance starts no cooldown, and the ordinary heartbeat brings the bot back
for another try.

## When a call happens

- Heartbeat: 10 s after every finished call. A round whose tool calls include
  `do_nothing`, or whose settled text says nothing with no tool calls at all,
  rests for the `30` s no-op interval instead, so a round that only steps aside
  or cannot say anything does not spend one call every 10 s; utterance and
  broadcast triggers can still pull the next call earlier.
- Audible utterance: any utterance the bot hears (same scene or an adjacent
  scene the room's voice rule lets through) schedules a call at
  `latest of (scene cooldown end, real voice playback end) + 1–3 s jitter`. The
  playback end is tracked from the room's own broadcast audio rather than
  estimated from the text: each voice chunk pushes the projected end forward by
  its own duration, a closing chunk resolves the stream at its projected end,
  and a stream whose closing chunk never arrives still resolves once it stays
  silent past that end. A voice that published no chunk at all resolves after a
  start timeout, so a dropped stream never silences a bot forever. Zero
  utterance ids — no synthesis, a preset without a recorded voice, a blocked
  utterance — keep the immediate schedule of `cooldown remaining + jitter`.
- Suppression: among the listener bots standing in the speaker's scene only
  the lowest player id schedules that utterance; bots in adjacent scenes all
  do. A bot whose call is already running keeps the entry but skips the
  scheduling.
- Self-trigger: the speaker's own delivered utterance schedules its next
  round the same way; combined with the one-sentence-per-reply rule this is how
  a bot speaks consecutively. A round with an empty reply ends the chain and
  the heartbeat takes over at its own interval.
- Broadcast: every bot keeps the broadcast in context, and one bot per scene
  schedules a call at
  `broadcast accepted + scene cooldown remaining + 1–3 s jitter`. The
  broadcast opens that cooldown in every scene, so a reply scheduled inside
  the window would be refused by it and rolled back from the bot's context. A
  bot whose call is already running keeps the entry but skips the scheduling.
- A script playback silences the bots without blinding them: every line the
  script broadcasts enters each bot's context as a heard dialogue line in
  order, but no call starts and no speech is published while the playback runs.
  A call already running still finishes; its result is discarded instead of
  published, because it answered a room the script has replaced. A deferred
  move or scheduled answer waits, and the ordinary heartbeat resumes after the
  playback ends. See [PLAY_SCRIPT.md](PLAY_SCRIPT.md).

## Compression

When a normal call reports a prompt occupancy over 100 000 tokens
(`bot_context_needs_compression(usage.prompt_tokens)`), the brain starts a
compression call at once; `mano_server_bots_update` also checks the last reported
occupancy before it opens the next ordinary call, so an oversized prompt is
summarized instead of being sent as a normal request, and a compression that
failed is retried on a later heartbeat rather than replayed forever. The call
is the same model, same options and the same fixed thinking budget, but no
tools, so a summarizer cannot answer with a tool call. The two messages
(`bot_compression_messages`):

- `system`: `You summarize roleplay conversations. Write a compact
third-person summary that keeps every fact another character would notice:
who is where, what happened, what was said and by whom, in the order it
happened. Keep the language the conversation used.`
- `user`: the whole transcript serialized by `bot_transcript_text`, one line
  per provider message — `[system] <content>`, heard lines verbatim (they
  already carry their speaker prefix), `You said: <content>` for assistant
  replies, `You called <name>(<arguments>)` per tool call, and
  `Tool result: <content>` per tool message.
  The summary is scrubbed of the model's thinking markers
  (`bot_sanitize_content`) and must stay non-empty and valid UTF-8: a summary
  that fails either test leaves the conversation untouched, logs one `WARN`
  (`logBotsCompressionEmpty`) and counts as a compression failure, because a
  summary of nothing would silently erase the conversation. A transport failure
  counts the same way. Two failures in a row mean the conversation can no longer
  be summarized, so it is discarded instead of paying for its full prompt on
  every heartbeat: the transcript returns to the bare system prompt, the fold
  watermark stays where the last fold left it so the lines that arrived meanwhile
  are still folded into the rebuilt transcript, and one `WARN`
  (`logBotsContextDiscarded`) names the bot.
  A successful summary replaces the transcript: fresh system prompt (persona and
  world background, identical to a normal call), one user message
  `Conversation summary: <summary>`, then the old transcript from its last
  `user` message on — the whole round that message opened, so an `assistant`
  message carrying tool calls and its `tool` results always travel together;
  without any `user` message only the system prompt and the summary survive. The
  admin window shows a localization-keyed notice that the context was
  compressed; that notice never enters the provider messages, while utterances
  heard while the compression call ran stay unfolded and bundle into the first
  user message of the next normal call. After success `context_tokens` and
  `cache_permille` return to zero, because the compression request itself
  described the conversation just replaced.
  A memo survives the compression untouched: it is not part of the transcript but a
  field of the bot, and the next round's situational prompt quotes it again in full.

## Usage accounting

`context_tokens` is the prompt occupancy of the latest normal call — the
provider's `usage.prompt_tokens`, falling back to `usage.total_tokens` when a
provider reports no prompt count — because that is the context the next call
pays for again. `cache_permille` is the cached share of the prompt tokens,
taken from the usage's cached-token fields
(`prompt_tokens_details.cached_tokens`, or DeepSeek's
`prompt_cache_hit_tokens`). The admin window footer shows both; nothing is
computed locally.

## Worked example

The host created the room `Kiang 世界` (29 scenes, among them the cell block
`牢房1`–`牢房7` around the hub `牢房过道`, and `图书室` reachable only through
`楼梯`). The room allows bots, with the model `qwen3.8-flash`. The admin adds
a bot for the character `樱羽艾玛` (expressions `正常, 哭泣, 生气, 坚决, 震惊`),
whose persona reads:

```text
你是幽灵牢房里的少女，说话简短、直接，对陌生人不设防，但对善意毫无抵抗力。
```

The bot spawns in `牢房过道`; the player `橘雪莉` stands there too. The call
uses `model: "qwen3.8-flash"`, `enable_thinking: true` and
`thinking_budget: 32000`; its `messages` array is:

```json
[
  {
    "role": "system",
    "content": "You are a character in the game world, and you play 樱羽艾玛. You are female. Your replies are treated directly as your speech; you cannot speak while the speech cooldown is active. Your speech is perceived by everyone in the current scene as text. When the room synthesizes voices, everyone in the current scene hears it too, and the sound carries to everyone within earshot in nearby scenes. You can call tools regardless of the speech cooldown. Your speech is spoken dialogue only: never narrate facial expressions, gestures, actions or inner thoughts, and never put anything in parentheses or brackets; say everything out loud as plain spoken sentences. Say exactly one sentence per reply; you will be prompted again after each delivered utterance, so continue longer thoughts over your following replies. Never speak to yourself: you never answer or continue your own utterances, and you only speak when somebody else can perceive you.\n\nYour persona is as follows:\n\n---\n你是幽灵牢房里的少女，说话简短、直接，对陌生人不设防，但对善意毫无抵抗力。\n---"
  },
  {
    "role": "user",
    "content": "橘雪莉: 艾玛？你也醒了吗？\nCurrent scene: 牢房过道. Present here: 橘雪莉 (female).\nAdjacent scenes: 牢房1, 牢房2, 牢房3, 牢房4, 牢房5, 牢房6, 牢房7, 楼梯.\nYour current expression: 正常."
  }
]
```

The request body's top-level `tools` array follows [Tools](#tools): the
always-offered set plus whichever of `move_to_adjacent_scene`,
`switch_expression`, `speak_preset` and `set_delivery_tone` this room qualifies
for. The heard line and situational prompt share the one bundled `user` message;
`Adjacent scenes` lists this map's own neighbours of `牢房过道` in map order
(`牢房1`–`牢房7` then `楼梯`), the expression line names `正常`, and the default
tone adds no line. The model answers `我们得先离开这条过道。`, which the room
publishes once moderation, cooldown and synthesis accept it. That delivered
utterance schedules the bot's own next round, whose user message is the fresh
situational prompt alone; the model may then call a tool:

```json
{ "name": "query_path_to_scene", "arguments": { "scene": "图书室" } }
```

which folds into a `tool` message `The path is: 审判庭入口过道, 玄关大厅,
楼梯, 图书室.` A later round could switch the expression with
`{"name": "switch_expression", "arguments": {"expression": "坚决"}}` or stay
silent with `do_nothing`.
