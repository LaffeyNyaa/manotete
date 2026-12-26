#ifndef MANOTETE_GAME_NET_SERVER_STATE_H
#define MANOTETE_GAME_NET_SERVER_STATE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_client.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room.h"

namespace manotete::game::net {
using server_detail::chat_pipeline;
using server_detail::voice_chunk_shape;
using server_detail::voice_stream_id;

class server_catalog;
class server_peers;
class server_roles;
class server_voice;
class server_scripts;
class server_bots;
class server_packet_io;

/// One item-action actor the host already resolved: either the peer or the
/// computer player that asked, with the names and item location it acts under.
struct item_actor {
    std::uint32_t id = 0;
    server_peer *peer = nullptr;
    server_bot *bot = nullptr;
    std::string name;
    std::string nickname;
    item::location where;
    std::int32_t scene = 0;
};

/// One item-action receiver a give resolved: either the peer or the computer
/// player that receives, with its display name and item location.
struct item_target {
    server_peer *peer = nullptr;
    server_bot *bot = nullptr;
    std::string name;
    item::location where;
};

/// The two player ids a give resolves between: the actor handing the item over
/// and the player it is offered to.
struct item_give_request {
    std::uint32_t actor = 0;
    std::uint32_t target = 0;
};

/// The host-side room state and the entry points that drive it.
class server_state : public server_state_accessors {
  public:
    server_state(session &session_data, const boot_digests &digests);

    /// Drops the extracted snapshot libraries and the folder they were
    /// extracted to; the shared library files themselves stay untouched.
    ~server_state();

    server_state(const server_state &) = delete;
    server_state &operator=(const server_state &) = delete;
    server_state(server_state &&) = delete;
    server_state &operator=(server_state &&) = delete;

    void send(std::uint32_t peer, msg type, const void *data,
              std::size_t size) const;

    void send_bulk(std::uint32_t peer, msg type, const void *data,
                   std::size_t size) const;

    void broadcast(msg type, const void *data, std::size_t size,
                   bool ingame_only);

    server_catalog_entry *catalog_add(const message_upload_offer &offer);

    [[nodiscard]] server_resource *
    resource_find(engine::core::const_byte_span hash);

    /// The same lookup for readers that only inspect the room, such as the
    /// bot membership's catalog checks.
    [[nodiscard]] const server_resource *
    resource_find(engine::core::const_byte_span hash) const;

    server_resource *resource_ensure(engine::core::const_byte_span hash,
                                     std::uint32_t size, std::string_view rel);

    void service_uploads();
    void send_catalog(std::uint32_t peer_id);

    /// Tells every peer the room now holds these bytes, once per resource.
    void announce_available(server_resource &resource);

    void handle_upload_part(server_peer &peer,
                            const message_resource_part &part,
                            std::size_t size);

    void handle_upload_done(server_peer &peer);

    void handle_resource_need(server_peer &peer,
                              const message_resource_need &need);

    void collect_reads();
    void update_downloads();

    /// Drops one resource's partial upload and the budget it charged, so every
    /// abandonment path releases the buffer's capacity as well.
    void drop_incoming(server_resource &resource);

    /// Records a transfer the room just queued for a peer, so the peer's
    /// repeat need inside the grace window is recognized.
    static void remember_transfer(server_peer &peer,
                                  engine::core::const_byte_span hash,
                                  std::uint64_t now);

    /// Whether the room already queued this file for the peer inside the grace
    /// window.
    static bool transfer_recent(const server_peer &peer,
                                engine::core::const_byte_span hash,
                                std::uint64_t now);

    /// Drops resources nothing references any more; a room that synced files
    /// whose providers left must not hold every entry forever. Called only at
    /// points where no caller keeps a resource pointer.
    void reclaim_resources();

    /// Logs resident, peak, peer, resource, upload and queued bytes, so a
    /// long-serving host shows when it grows; the platform reports nothing on
    /// Windows, where this returns silently.
    void log_memory();

    // Items
    [[nodiscard]] bool room_host_roles() const;

    void handle_item_list_request(server_peer &peer);

    void handle_item_create(server_peer &peer,
                            const message_item_record &record);

    void handle_item_update(server_peer &peer,
                            const message_item_record &record);

    void handle_item_delete(server_peer &peer,
                            const message_item_delete &remove);

    void handle_item_action(server_peer &peer,
                            const message_item_action_request &request);

    void handle_item_sync_confirm(server_peer &peer,
                                  const message_item_sync_confirm &confirm);

    [[nodiscard]] item_error item_action(std::uint32_t player_id,
                                         item::action_kind kind,
                                         item::action_request request);

    /// Whether the player's own search cooldown has elapsed, so a computer
    /// player learns it must wait instead of mistaking a silent drop for an
    /// empty scene.
    /// @param player_id The peer or computer player that would search.
    /// @return True when a search may run now.
    [[nodiscard]] bool item_search_ready(std::uint32_t player_id) const;

    void item_update(std::uint64_t now);
    void item_list_for_join(server_peer &peer);
    void item_remember_scene(const server_peer &peer);

    [[nodiscard]] std::int32_t
    item_reconnect_scene(const server_peer &peer, std::int32_t fallback) const;

    void item_peer_left(std::uint32_t peer_id);
    void item_bot_removed(const server_bot &bot);

    // Admission, updates and memory
    void client_connected(std::uint32_t peer);
    void client_disconnected(std::uint32_t peer);

    void receive(std::uint32_t peer, msg type, const void *data,
                 std::size_t size);

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void update();

    void refresh_room();
    void open_room();
    void close_room(std::string_view reason_key);

    // Message handlers
    void handle_bot_add(server_peer &peer, const message_claim &claim);
    void handle_bot_list(server_peer &peer);

    void handle_bot_history(server_peer &peer,
                            const message_bot_request &request);

    void handle_hello(server_peer &peer, const message_hello &hello);
    void handle_join(server_peer &peer);
    void handle_enter(server_peer &peer, const message_claim &claim);
    void handle_offer(server_peer &peer, const message_upload_offer &offer);
    void handle_chat(server_peer &peer, const message_chat &chat);
    void handle_move(server_peer &peer, const message_move &move);
    void handle_teleport(server_peer &peer, const message_teleport &teleport);
    void handle_stand(server_peer &peer, const message_stand &stand);

    void handle_expression(server_peer &peer,
                           const message_expression &expression);

    void handle_admin_login(server_peer &peer,
                            const message_admin_login &login);

    void handle_kick(server_peer &peer, const message_kick &kick);

    void handle_broadcast(server_peer &peer, const message_broadcast &payload);

    void handle_pong(server_peer &peer, const message_ping &pong);
    void handle_script_add(server_peer &peer, const message_script_add &add);

    void handle_script_remove(server_peer &peer,
                              const message_script_remove &remove);

    void handle_script_play(server_peer &peer, const message_script_play &play);
    void handle_script_stop(server_peer &peer, const message_script_stop &stop);

    // Catalog and resources
    bool publish_local_file(session &session_data, resource_kind kind,
                            std::string_view rel, bool owned);

    bool register_local_offer(session &session_data, resource_kind kind,
                              std::string_view rel, std::string_view path,
                              std::uint32_t size,
                              engine::core::const_byte_span digest, bool owned);

    void
    broadcast_catalog_entries(std::span<const message_catalog_entry> entries);

    [[nodiscard]] const server_catalog_entry *
    catalog_find(std::uint32_t owner, std::string_view rel) const;

    server_catalog_entry *catalog_find(std::uint32_t owner,
                                       std::string_view rel);

    void collect_local_publishes();
    void rebuild_rows();
    bool write_resource(server_resource &resource);
    void warn_read_failed(std::string_view path);

    /// Row of the catalog entry named by owner and rel, remembering the hit so
    /// a burst of offers never rescans a whole library's catalog.
    /// @param owner Resource owner the row must belong to.
    /// @param rel Resource path inside that owner's library.
    /// @return The row index, or an empty value when the room holds no such
    ///         entry.
    [[nodiscard]] std::optional<std::size_t>
    catalog_row(std::uint32_t owner, std::string_view rel) const;

    /// Row of the resource carrying `hash`, remembering the hit like
    /// `catalog_row` does.
    /// @param hash Content digest the resource must carry.
    /// @return The row index, or an empty value when the room holds no such
    ///         resource.
    [[nodiscard]] std::optional<std::size_t>
    resource_row(engine::core::const_byte_span hash) const;

    /// Queues one finished read as a transfer on the peer that asked for it,
    /// refusing a digest it already receives.
    /// @param peer Peer whose transfer list may take the job.
    /// @param job Finished read to serve.
    static void queue_read_transfer(server_peer &peer,
                                    const resource_read &job);

    /// Offers one prepared item image into the room's catalog: the digest and
    /// size must be sane, the rel must be the address the digest derives, and
    /// an existing row for the same content must still agree with it.
    /// @param peer Uploading peer, whose id becomes the row's provider.
    /// @param offer Borrowed upload offer; the caller keeps ownership.
    void accept_item_image_offer(server_peer &peer,
                                 const message_upload_offer &offer);

    // Peers and room snapshots
    void reject_peer(server_peer &peer, std::string_view reason,
                     bool warning) const;

    [[nodiscard]] std::uint32_t member_count() const;
    void try_accept();
    [[nodiscard]] bool accept_pending() const;
    void send_cooldown(const server_peer &peer);
    server_peer *peer_find(std::uint32_t id);
    [[nodiscard]] const data::map *server_map() const;

    [[nodiscard]] message_room_state
    room_snapshot(const session &session_data) const;

    void broadcast_room();

    /// Whether a peer's outgoing queue has stopped draining past the snapshot
    /// backlog ceiling, so one more whole-room snapshot would only grow the
    /// memory the room pins for a link that cannot read it.
    /// @param peer Id of the peer to probe.
    /// @return True when the peer is past `server_snapshot_backlog_bytes`.
    [[nodiscard]] bool snapshot_backlogged(std::uint32_t peer) const;

    /// Sends the current room snapshot to every peer whose earlier one was
    /// skipped and whose queue has drained since. The snapshot replaces the
    /// whole state, so the newest one catches a stalled peer up in one message,
    /// which is why a skipped snapshot is dropped instead of queued behind the
    /// backlog that caused the skip.
    void flush_room_snapshots();

    void request_room_refresh();
    void remove_peer(std::size_t index);

    // Roles and standing
    [[nodiscard]] std::int32_t spawn_scene() const;
    void roles_build(const boot_digests &digests);
    void roles_send(std::uint32_t peer_id);
    void roles_broadcast();
    server_role *role_find(std::string_view character_id);
    server_role *role_of_peer(std::uint32_t peer_id);
    server_role *role_of_virtual(std::uint32_t id);
    void roles_hold(server_role &role, server_peer &peer);
    void roles_release(server_role &role);
    void roles_mirror(const server_peer &peer);

    void roles_remember(const server_peer &peer, std::string_view text,
                        bool voiced, bool preset_voiced = false);

    void roles_fill_room(message_room_state &room) const;
    [[nodiscard]] std::span<const message_player> standing_room();

    [[nodiscard]] bool standing_join(server_peer &moving,
                                     const message_player &target);

    void standing_leave(const message_player &departing);

    // Voice and music
    void voice_stream_publish(const voice_stream_id &line, std::uint64_t now);

    void voice_stream_note_chunk(const voice_stream_id &line,
                                 const voice_chunk_shape &chunk,
                                 std::uint64_t now);

    std::optional<std::uint64_t>
    voice_stream_finished_at(std::uint32_t utterance);

    void voice_stream_forget_speaker(std::uint32_t speaker);
    void start_preset_voice(const voice_stream_id &line, std::string_view path);
    void cancel_preset_voice(std::uint32_t speaker);
    void update_preset_voices();

    void broadcast_voice_pcm(std::uint32_t speaker,
                             std::optional<std::int32_t> scene,
                             std::uint32_t sample_rate,
                             const std::int16_t *samples,
                             std::uint32_t frame_count, std::uint32_t utterance,
                             bool last);

    void start_room_music();
    void advance_room_music();
    void stop_room_music();
    void resume_room_music(std::uint32_t index);
    void broadcast_global_music(std::uint32_t index);
    void broadcast_voice_status(const assets::voice_status_event &event);

    // Scripts
    bool script_add(std::string_view name);
    void script_remove(std::string_view name);
    void collect_script_publishes();
    [[nodiscard]] bool script_ready(const server_script &script) const;
    [[nodiscard]] bool scripts_ready() const;

    bool script_play(std::string_view name,
                     std::optional<std::int32_t> teleport_scene);

    void script_stop(bool teleport);
    void update_script_playback();
    void script_send_state(std::uint32_t peer);

    script_error script_start(std::string_view name,
                              std::optional<std::int32_t> teleport_scene);

    void collect_script_snapshots();
    void script_send_list(std::uint32_t peer);
    void script_refresh_list();
    void script_uploader_left(std::uint32_t uploader);

    // Bots
    void bot_add(const message_claim &claim, std::uint32_t admin_peer);
    void bot_remove(std::uint32_t player_id);
    void bot_fill_room(message_room_state &room) const;
    server_bot *bot_find(std::uint32_t player_id);
    void bot_announce(const server_bot &bot);

    void bot_push_entry(server_bot &bot, bot_entry_kind kind,
                        const bot_entry_speech &speech);

    void bot_announce_list(std::uint32_t to_peer);

    void bot_send_history(std::uint32_t to_peer,
                          const message_bot_request &request);

    void bot_update();

    void bot_hear_chat(const chat_source &source, std::string_view speaker_name,
                       std::string_view text, std::uint32_t utterance);

    void bot_hear_broadcast(std::string_view text);
    void bot_hear_script_line(std::string_view name, std::string_view text);
    void bot_resume_script();

    void bot_observe_move(std::uint32_t mover_id, std::string_view mover_name,
                          std::int32_t from_scene, std::int32_t to_scene);

    void bot_observe_join(std::string_view name, std::uint32_t exclude_id = 0);
    void bot_observe_leave(std::string_view name, std::uint32_t exclude_id = 0);
    void bot_speech_update(server_bot &bot);
    void bot_move(server_bot &bot, std::int32_t scene);
    void bot_set_expression(server_bot &bot, std::uint32_t index);
    void bot_brain_update(server_bot &bot);
    void bot_start_call(server_bot &bot, bool compression, std::uint64_t now);
    void bot_collect_call(server_bot &bot, std::uint64_t now);
    void bot_discard_pending_call(server_bot &bot);
    void bot_mirror_role(const server_bot &bot);

    [[nodiscard]] const data::character *
    library_character_find(std::string_view character_id) const;

    bool bot_enter(server_bot &bot);
    void bot_resolve_media_paths(server_bot &bot);
    void bot_publish_character(std::string_view character_id);
    void collect_bot_publishes();
    void bot_take_role(server_bot &bot, server_role &role);
    server_role *bot_held_role(const server_bot &bot);
    [[nodiscard]] bool bot_speech_synthesized(const server_bot &bot) const;

    // Other room operations
    chat_pipeline chat_publish(std::uint32_t speaker_id,
                               const message_player &info, std::int32_t scene,
                               std::string_view text, data::tts_tone tone,
                               const session_character *character,
                               const play::preset *preset = nullptr,
                               std::uint8_t preset_field = 0,
                               std::uint32_t *published_utterance = nullptr);

    void send_script_result(std::uint32_t peer, script_action action,
                            script_error reason, std::string_view name) const;

  private:
    void broadcast_voice(std::uint32_t speaker,
                         std::optional<std::int32_t> scene,
                         std::uint32_t sample_rate,
                         std::span<const std::int16_t> samples,
                         std::uint32_t frame_count, std::uint32_t utterance,
                         bool last);

    void pick_up_verified_resources(session &session_data);
    void ping_peer(server_peer &peer, std::uint64_t now) const;
    void pump_voice_streams(session &session_data);
    const server_peer *loading_peer(std::uint32_t self_id);
    accept_view view_of(server_peer &peer);
    void send_wait_status(server_peer &peer, const accept_view &view) const;

    bool accept_ready_peer(std::int32_t spawn, server_peer &peer,
                           std::uint64_t now);

    bool is_gate_reachable();

    [[nodiscard]] std::vector<std::string>
    bot_adjacent_scene_names(const server_bot &bot) const;

    bool bot_note_situation(server_bot &bot);
    std::vector<engine::online::chat_tool> bot_round_tools(server_bot &bot);
    void bot_apply_item_calls(server_bot &bot, bot_action &action);

    void bot_append_tool_traffic(server_bot &bot, const bot_call_result &result,
                                 const bot_action &action,
                                 std::string_view reply_text);

    void bot_finish_normal(server_bot &bot, bot_call_result &result,
                           std::uint64_t now);

    void bot_finish_compression(server_bot &bot, bot_call_result &result);
    void bot_refuse(std::uint32_t admin_peer, bot_add_reason reason) const;
    void bot_resolve_voice_waits(server_bot &bot);

    bot_speak_outcome bot_speak(server_bot &bot, std::string_view text,
                                std::uint32_t *published_utterance,
                                std::optional<std::size_t> preset_index);

    void bot_send_entry(const message_bot_entry &message);
    bool catalog_rel_available(std::uint32_t owner, std::string_view rel);

    std::string_view catalog_resource_path(std::uint32_t owner,
                                           std::string_view rel);

    std::vector<bot_publish_file>
    collect_publish_files(std::string_view character_id);

    [[nodiscard]] static std::vector<std::uint8_t>
    item_encode_list(const std::vector<item::definition> &source,
                     std::uint32_t generation, bool pending);

    void item_send_list(std::uint32_t peer_id, bool pending);
    void item_broadcast_committed();
    void item_broadcast_pending();

    void item_reply_result(std::uint32_t peer_id, item_admin_action action,
                           item_error reason, std::uint32_t item_id) const;

    [[nodiscard]] item_error item_submit(server_peer &peer,
                                         item_admin_action action,
                                         const item::definition &candidate);

    [[nodiscard]] item_error
    item_validate_definition(item::definition &candidate,
                             const item::definition *original);

    [[nodiscard]] item_error
    item_validate_scene_location(std::int32_t scene) const;

    [[nodiscard]] item_error item_validate_role_location(item::location &where);

    [[nodiscard]] bool item_match_peer_location(item::location &where);
    [[nodiscard]] bool item_match_bot_location(item::location &where);

    [[nodiscard]] item_error
    item_validate_player_location(item::location &where,
                                  const item::definition *original);

    [[nodiscard]] item_error
    item_validate_location(item::location &where,
                           const item::definition *original);

    [[nodiscard]] item_error
    item_validate_image(const item::definition &candidate) const;

    [[nodiscard]] bool item_commit_ready() const;
    void item_check_commit();
    void item_commit_pending();

    [[nodiscard]] const item::definition *
    item_find_definition(std::uint32_t id) const;

    [[nodiscard]] item::definition *item_find_definition(std::uint32_t id);

    [[nodiscard]] std::optional<item_actor>
    item_find_actor(std::uint32_t player_id);

    [[nodiscard]] bool item_actor_holds(const item_actor &actor,
                                        const item::definition &entry);

    void item_send_actor_event(const item_actor &actor,
                               const item::action_event &event);

    [[nodiscard]] item::location item_actor_location(server_peer *peer,
                                                     server_bot *bot);

    [[nodiscard]] bool item_scene_valid(std::int32_t scene) const;

    [[nodiscard]] item_error item_search(item_actor &actor);

    [[nodiscard]] item_error item_show(const item_actor &actor,
                                       const item::definition &entry);

    [[nodiscard]] item_error item_give(item_actor &actor,
                                       item::definition &entry,
                                       std::uint32_t target_player_id);

    [[nodiscard]] item_error item_drop(const item_actor &actor,
                                       item::definition &entry);

    [[nodiscard]] std::optional<item_target>
    item_give_target(const item_give_request &request, std::int32_t scene);

    [[nodiscard]] static item::action_event
    item_event_base(const item_actor &actor, const item::definition &entry);

    void handle_query(server_peer &peer, const message_query &query);
    join_admission mark_joined(server_peer &peer);
    void deny_claim(server_peer &peer, std::string_view character_id) const;
    bool claim_room_role(server_peer &peer, std::string_view character_id);
    bool hash_unreferenced(engine::core::const_byte_span hash);
    void discard_probe();
    void request_probe(std::size_t map_index);

    void accept_snapshot_offer(server_peer &peer,
                               const message_upload_offer &offer);

    bool send_transfer_chunk(server_peer &peer, server_transfer &transfer,
                             std::uint8_t *buffer);

    void send_peer_transfers(server_peer &peer, std::uint64_t now,
                             std::uint8_t *buffer);

    bool submit_resource_read(server_peer &peer,
                              const server_resource &resource,
                              engine::core::const_byte_span hash);

    server_peer *peer_by_id(std::uint32_t id);
    void republish_resource(const resource_read &job);
    message_roles roles_payload();
    void history_send(std::uint32_t peer_id, const server_role &role);

    void standing_retarget(std::uint32_t departing, std::uint32_t old_anchor,
                           std::uint32_t adopt, std::int32_t scene);

    const data::script_document *library_script(std::string_view name);
    server_script *held_script(std::string_view name);

    std::uint32_t script_music_slot(bool same_map,
                                    const std::vector<std::size_t> &playlist,
                                    std::string_view music_id);

    server_script_line flatten_line(const data::store &store,
                                    std::string_view rel_prefix, bool same_map,
                                    const std::vector<std::size_t> &playlist,
                                    const character_cast &cast,
                                    std::string_view background, bool echo,
                                    const data::script_line &line,
                                    std::vector<play::character> &speakers);

    std::vector<server_script_line>
    flatten_script(const data::store &store, std::string_view rel_prefix,
                   const data::script_document &script,
                   const data::map *bound_map,
                   std::vector<play::character> &speakers);

    message_script_line line_message(std::size_t index);
    void send_script_state(std::uint32_t peer);
    void stage_line();
    void finish_script(bool teleport);
    server_script *find_script(std::string_view name);
    server_script *find_script_generation(std::uint32_t generation);
    bool snapshot_rel_claimed(std::string_view rel);
    std::string snapshot_root_for(std::uint32_t generation);
    std::string snapshot_root(std::uint32_t generation);
    void drop_snapshot_entry(std::uint32_t generation, script_error reason);
    void erase_snapshot_catalog(std::string_view prefix);
    message_script_list script_list_of();

    bool register_snapshot_files(server_script &entry,
                                 const script_snapshot_result &result);

    void finish_snapshot_job(script_snapshot_result &result);

    bool snapshot_transfer_in_flight(const server_script &entry,
                                     const server_catalog_entry *offer);

    bool wait_snapshot_resource(server_script &entry,
                                const server_catalog_entry *offer,
                                std::uint32_t generation);

    bool submit_snapshot_job(server_script &entry,
                             const server_resource &resource,
                             const std::string &root, std::uint64_t now);

    bool advance_snapshot_entry(std::uint32_t generation);
    bool upload_still_running(server_peer &peer, std::uint64_t now);

    bool request_peer_upload(server_peer &peer, std::uint64_t now,
                             bool *waiting_on_other);

    void stop_preset_stream(const preset_voice &voice);
    server_voice_stream *voice_stream_find(std::uint32_t utterance);
    void voice_stream_store(const server_voice_stream &record);

}; // class server_state
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_STATE_H
