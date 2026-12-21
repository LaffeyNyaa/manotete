#ifndef MANOTETE_GAME_NET_SERVER_INTERNAL_H
#define MANOTETE_GAME_NET_SERVER_INTERNAL_H

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/tone.h"
#include "manotete/game/net/server.h"

namespace manotete::game::data {
class store;
struct script_document;
} // namespace manotete::game::data

/// Message handlers and helpers shared by the server's translation units. The
/// room keeps one source file per message group, so the group entry points stay
/// declared here even though only the server calls them.
namespace manotete::game::net::server_detail {
/// Which stage of the shared utterance pipeline stopped an utterance; only
/// `Published` reached the room.
enum class chat_pipeline : std::uint8_t { Published = 0, Cooldown, Blocked };

/// The utterance pipeline every speaker shares: scene cooldown, moderation,
/// broadcast, role memory and synthesis. A peer the moderation or the scene
/// cooldown rejects gets its own wire message here; the caller only repeats the
/// outcome to whoever else must know. `character` carries the speaker's voice
/// data when the room's runtime copy is not the source, which is how a bot
/// speaks before its player object holds a loaded character. `tone` is the
/// delivery the speaker asked for and reaches the model only when it accepts
/// one. `preset` is the character preset the speaker chose, with its one-added
/// wire ordinal in `preset_field`, so a preset with a recorded voice streams
/// that file instead of synthesis. `published_utterance` receives the
/// utterance id the pipeline published, so a caller that must wait for the
/// audio can track the real stream; it stays zero when nothing was published.
chat_pipeline chat_publish(server_state &state, std::uint32_t speaker_id,
                           const message_player &info, std::int32_t scene,
                           std::string_view text, data::tts_tone tone,
                           const session_character *character,
                           const play::preset *preset = nullptr,
                           std::uint8_t preset_field = 0,
                           std::uint32_t *published_utterance = nullptr);

/// Which utterance's stream one call speaks about: the utterance id, the
/// speaker and the scene it came from. A struct so an id can never be passed
/// in another's place.
struct voice_stream_id {
    std::uint32_t utterance = 0;
    std::uint32_t speaker = 0;
    std::optional<std::int32_t> scene;
};

/// The audio shape of one arriving chunk: its rate, its frame count and
/// whether it closes the stream. A struct so rate and count stay in order.
struct voice_chunk_shape {
    std::uint32_t sample_rate = 0;
    std::uint32_t frame_count = 0;
    bool last = false;
};

/// Starts tracking the broadcast voice an accepted utterance will publish; a
/// new utterance of the same speaker replaces its predecessor, because the
/// room stops the old audio the way the dialog stops the last line.
void voice_stream_publish(server_state &state, const voice_stream_id &line,
                          std::uint64_t now);

/// Records one broadcast voice chunk of an utterance, moving its projected
/// playback end forward; both synthesized speech and preset PCM reach this,
/// so a waiting bot never depends on the client's mix. A stream first seen
/// here starts at `now`, so a chunk that arrives without a publish still
/// resolves.
void voice_stream_note_chunk(server_state &state, const voice_stream_id &line,
                             const voice_chunk_shape &chunk, std::uint64_t now);

/// Reports whether one stream's audio really drained and, if so, the first
/// tick a bot may speak after it: the projected playback end plus the tail
/// margin. A stream whose closing chunk never arrives counts as drained once
/// it stays silent past its projected end, and a stream that never produced a
/// chunk resolves after a start timeout, so a wait never hangs on a lost
/// stream.
std::optional<std::uint64_t> voice_stream_finished_at(server_state &state,
                                                      std::uint32_t utterance);

/// Drops one speaker's pending stream records, because a departure or a
/// replacement stream means a wait on them can never complete on time.
void voice_stream_forget_speaker(server_state &state, std::uint32_t speaker);

/// Adds one computer player for an admin window; a non-admin's request is
/// ignored, and the outcome travels in a bot result message.
void handle_bot_add(server_state &state, server_peer &peer,
                    const message_claim &claim);

void handle_bot_list(server_state &state, server_peer &peer);

/// Sends one bot's conversation history to one admin window.
void handle_bot_history(server_state &state, server_peer &peer,
                        const message_bot_request &request);

void handle_hello(server_state &state, server_peer &peer,
                  const message_hello &hello);

void handle_join(server_state &state, server_peer &peer);

void handle_enter(server_state &state, server_peer &peer,
                  const message_claim &claim);

void handle_offer(server_state &state, server_peer &peer,
                  const message_upload_offer &offer);

void handle_chat(server_state &state, server_peer &peer,
                 const message_chat &chat);

void handle_move(server_state &state, server_peer &peer,
                 const message_move &move);

void handle_teleport(server_state &state, server_peer &peer,
                     const message_teleport &teleport);

void handle_stand(server_state &state, server_peer &peer,
                  const message_stand &stand);

void handle_expression(server_state &state, server_peer &peer,
                       const message_expression &expression);

void handle_admin_login(server_state &state, server_peer &peer,
                        const message_admin_login &login);

void handle_kick(server_state &state, server_peer &peer,
                 const message_kick &kick);

/// Publishes a logged-in admin's map-wide broadcast to every scene.
void handle_broadcast(server_state &state, server_peer &peer,
                      const message_broadcast &broadcast);

void handle_pong(server_state &state, server_peer &peer,
                 const message_ping &pong);

/// Refuses a peer and drops it once the reason has had time to arrive.
/// `warning` lifts the log line to a WARN: a rejected handshake version means
/// a machine is running a stale build, which an operator has to be able to
/// find in the log, while a full room is ordinary traffic.
void reject_peer(server_state &state, server_peer &peer,
                 std::string_view reason, bool warning);

/// Broadcasts these catalog rows as one batched packet; the room publishes a
/// single new row through the same shape, so the client decodes one kind of
/// catalog message everywhere.
void broadcast_catalog_entries(server_state &state,
                               std::span<const message_catalog_entry> entries);

/// The wire message for one catalog row: its table entry and the resource it
/// names, whose absence or unreadiness simply reports as unavailable.
message_catalog_entry catalog_message(const server_catalog_entry &entry,
                                      const server_resource *resource);

/// Queues an accepted utterance for translation and synthesis; returns the
/// utterance the queue assigned, or zero when nothing was queued. A non-zero
/// `utterance` pins the id the caller already reserved, so a script's
/// synthesized voice stays inside the range its recorded voice uses and the
/// client exempts it like a script line.
std::uint32_t synthesize(session &session_data, std::uint32_t speaker,
                         std::int32_t scene, std::string_view text,
                         const session_character &character_data,
                         data::tts_tone tone, std::uint32_t utterance);

/// Decodes a preset voice file on a worker; the main thread then streams its
/// PCM chunks in real time. The Chat broadcast already went out, so a file that
/// cannot be decoded simply produces no audio.
void start_preset_voice(server_state &state, const voice_stream_id &line,
                        std::string_view path);

/// Stops whatever preset voice one speaker still decodes or streams, because a
/// new utterance replaces it the way the dialog replaces the last line.
void cancel_preset_voice(server_state &state, std::uint32_t speaker);

/// Collects finished preset decodes and streams every preset voice at the pace
/// of its own sample rate, dropping a stream whose speaker left the room.
void update_preset_voices(server_state &state);

/// Broadcasts one mono 16-bit PCM chunk on the room's ordinary voice path, so a
/// preset voice reaches clients exactly like synthesized speech.
void broadcast_voice_pcm(server_state &state, std::uint32_t speaker,
                         std::optional<std::int32_t> scene,
                         std::uint32_t sample_rate, const std::int16_t *samples,
                         std::uint32_t frame_count, std::uint32_t utterance,
                         bool last);

/// The name a presence is listed under: the character it plays, or its own
/// nickname before it picked one.
std::string presence_name(const message_player &info);

/// The wire flag of a stage the room serves online.
std::uint8_t online_flag(bool enabled, bool online);

/// Whether a snapshot archive rel is one flat ZIP directly under
/// `room-scripts/snapshots/`; the only place a script upload may live.
bool script_snapshot_rel_valid(std::string_view rel);

/// Every catalogued file one script document needs from the store it was read
/// from: its document, the bound map's scene images and music, the sprites its
/// actors stand in and the recorded voices its lines carry, with absolute
/// paths in that store.
std::vector<script_publish_file>
script_asset_files(const data::store &store,
                   const data::script_document &script);

/// Reports the outcome of one script action to the peer that asked.
void send_script_result(server_state &state, std::uint32_t peer,
                        script_action action, script_error reason,
                        std::string_view name);

/// Handles one admin's ScriptAdd: validates the name and snapshot rel, adds an
/// unpublished room script entry and answers with a ScriptResult.
void handle_script_add(server_state &state, server_peer &peer,
                       const message_script_add &add);

/// Handles one admin's ScriptRemove and answers with a ScriptResult.
void handle_script_remove(server_state &state, server_peer &peer,
                          const message_script_remove &remove);

/// Handles one admin's ScriptPlay and answers with a ScriptResult.
void handle_script_play(server_state &state, server_peer &peer,
                        const message_script_play &play);

/// Handles one admin's ScriptStop and answers with a ScriptResult.
void handle_script_stop(server_state &state, server_peer &peer,
                        const message_script_stop &stop);

/// Starts one room script and reports why it cannot play, None on success.
script_error script_start(server_state &state, std::string_view name,
                          std::optional<std::int32_t> teleport_scene);

/// Polls snapshot preparation: times out a missing upload, queues a worker for
/// an available archive and registers the finished ones. Called from
/// collect_script_publishes so it stays on the serving thread.
void collect_script_snapshots(server_state &state);

/// Sends one peer the current room script list.
void script_send_list(server_state &state, std::uint32_t peer);

/// Broadcasts the room script list when some row changed since the last send.
void script_refresh_list(server_state &state);

/// Drops a leaving uploader's unpublished script entries and the snapshot
/// catalog rows they no longer need; published scripts stay playable.
void script_uploader_left(server_state &state, std::uint32_t uploader);
} // namespace manotete::game::net::server_detail

namespace manotete::game::net {
/// What one peer's attempt to become a room member ended as; a full room
/// refuses a newcomer, while a peer that is already a member is not refused
/// when a computer player took the last slot in the meantime.
enum class join_admission : std::uint8_t { Joined = 0, AlreadyMember, Full };

/// Finds the catalog row one machine provides for a name, or nullptr.
const server_catalog_entry *catalog_find(const server_state &state,
                                         std::uint32_t owner,
                                         std::string_view rel);

/// The same lookup for a path that will edit or record the row.
server_catalog_entry *catalog_find(server_state &state, std::uint32_t owner,
                                   std::string_view rel);

/// Registers the host files whose worker hashing finished, in the catalog of
/// the room that asked for them; called from the room's update pass so the
/// registration stays on the serving thread.
void collect_local_publishes(server_state &state);

/// Re-records every catalog and resource row after a bulk removal shifted
/// them, so a recording can never outlive the rows it named.
void rebuild_rows(server_state &state);

/// Whether the room may take one more member. Every path into the room,
/// including a computer player's, consults this one rule.
join_admission admit_member(bool already_joined, std::uint32_t members,
                            std::uint32_t capacity);

/// Everyone the room counts against its capacity: peers that entered plus the
/// computer players, which hold a slot each like a peer does.
std::uint32_t member_count(const server_state &state);

/// The same count over one room snapshot, so membership rules stay testable
/// without a running server.
std::uint32_t member_slots(const std::vector<server_peer> &peers,
                           const std::vector<server_bot> &bots);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_INTERNAL_H
