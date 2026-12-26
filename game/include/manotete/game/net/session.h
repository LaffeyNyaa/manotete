#ifndef MANOTETE_GAME_NET_SESSION_H
#define MANOTETE_GAME_NET_SESSION_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/network/host_types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/voice_prep.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_view.h"

namespace manotete::game::net {
using json = nlohmann::ordered_json;
class session_boot;
class session_resources;
class session_voice;
class session_bots;
class session_scripts;
class session_loading;
class session_messages;
class session_commands;
class session_room;
class session_net;
class session_downloads;
class session_load;
class voice_prep;
class session_messages_room;
class session_messages_catalog;
class session_messages_voice;
class session_items;

/// One net session: a client socket, a host server when this machine hosts, and
/// the room state both sides share. Behaviour is split among composed internal
/// classes, each with its own single-TU Pimpl; the session owns the shared data
/// block and forwards their public operations.
class session {
  public:
    session(core::game &game_state, const session_config &config);
    ~session();
    session(const session &) = delete;
    session &operator=(const session &) = delete;
    session(session &&) = delete;
    session &operator=(session &&) = delete;

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void update();

    void flush() const;

    [[nodiscard]] std::optional<int> active_download_index() const;
    [[nodiscard]] bool admin_available() const;
    void advance_boot();
    void apply_admin_result(const message_admin_result &result);
    void apply_bot_entry(const message_bot_entry &entry);
    void apply_bot_list(const message_bot_list &list);
    void apply_bot_result(const message_bot_result &result);
    void apply_bot_state(const message_bot_state &bot);
    void apply_catalog_batch(const void *data, std::size_t size);

    void apply_catalog_end([[maybe_unused]] const void *data,
                           [[maybe_unused]] std::size_t size);

    void apply_catalog_remove(const message_catalog_remove &remove);

    void apply_character_json(session_player &player,
                              const character_json &parsed);

    void apply_chat_rejected_message(const message_chat_rejected &rejected);
    void apply_cooldown(const message_cooldown &cooldown);
    void apply_cooldown_batch(const void *data, std::size_t size);
    void apply_enter_accepted(const message_enter_accepted &accepted);
    void apply_global_music(std::uint32_t index);
    void apply_global_music_message(const message_global_music &music);

    void apply_item_delete(const message_item_delete &remove);
    void apply_item_event(const message_item_event &event);
    void apply_item_list(const void *data, std::size_t size);
    void apply_item_result(const message_item_result &result);
    void confirm_item_sync();

    void apply_kicked([[maybe_unused]] const void *data,
                      [[maybe_unused]] std::size_t size);

    void apply_parsed_expressions(const session_player &player,
                                  const character_json &parsed,
                                  session_character &character_data) const;

    void apply_parsed_presets(const session_player &player,
                              const character_json &parsed,
                              session_character &character_data);

    void apply_ping(const message_ping &ping);
    void apply_reject(const message_reject &reject);

    void apply_resource_part(const message_resource_part &part,
                             const std::uint8_t *body, std::size_t body_size);

    void apply_resource_ready(const message_resource_ready &ready);
    void apply_role_denied([[maybe_unused]] const message_role_denied &denied);

    void apply_role_history(const message_history &header,
                            const std::uint8_t *body, std::size_t body_size);

    void apply_roles(const message_roles &payload);
    void apply_roles_message(const message_roles &roles);
    void apply_room_closed(const message_room_closed &closed);
    void apply_room_script_list(const message_script_list &list);
    void apply_room_script_result(const message_script_result &result);
    void apply_room_state(const message_room_state &state);
    void apply_room_state_message(const message_room_state &room);
    void apply_room_state_packet(const void *data, std::size_t size);
    void apply_script_line_message(const message_script_line &line);
    void apply_script_state_message(const message_script_state &status);

    void apply_upload_done([[maybe_unused]] const void *data,
                           [[maybe_unused]] std::size_t size);

    void apply_upload_request(const message_upload_request &request);
    void apply_wait_status(const message_wait_status &status);
    void apply_welcome(const message_welcome &welcome);
    void bind_server();
    [[nodiscard]] std::string_view boot_detail_key() const;
    [[nodiscard]] float boot_progress() const;
    [[nodiscard]] bool can_speak() const;
    [[nodiscard]] bool can_use_items() const;

    /// True when this session plays with the room's role list rather than the
    /// local character library, including an empty host-provided catalog.
    [[nodiscard]] bool uses_host_roles() const;

    [[nodiscard]] bool character_load(session_player &player);

    [[nodiscard]] std::optional<int>
    chunk_target(engine::core::const_byte_span hash) const;

    void clear_script_uploads();
    void client_send(msg type, const void *data, std::size_t size);

    void client_send_on(msg type, const void *data, std::size_t size,
                        std::uint32_t channel);

    void clone_host_voices();
    void collect_offer(const std::shared_ptr<offer_job> &job);
    void connect_local();
    [[nodiscard]] std::uint32_t cooldown_remaining(std::uint64_t now_ms) const;
    [[nodiscard]] bool download_active() const;

    void enqueue_offer(std::string_view rel, std::string path,
                       resource_kind kind, std::uint32_t owner);

    [[nodiscard]] std::string_view error_text() const;

    [[nodiscard]] const retained_voice *
    find_retained_voice(std::uint32_t utterance) const;

    void format_sync_stats(char *detail, std::size_t capacity) const;
    void handle_bot_entry(const message_bot_entry &entry);
    void handle_bot_list(const message_bot_list &list);
    void handle_bot_result(const message_bot_result &result);
    void handle_bot_state(const message_bot_state &bot);
    void handle_broadcast_line(const message_broadcast &broadcast);

    void handle_build_failure(std::string_view rel,
                              script::room_snapshot_status status);

    [[nodiscard]] bool handle_catalog_room_message(std::uint32_t type,
                                                   const void *data,
                                                   std::size_t size);

    void handle_chat(const message_chat &chat);
    void handle_chat_line(const message_chat &chat);

    void handle_chat_message(std::uint32_t type, const void *data,
                             std::size_t size);

    void handle_chat_rejected(
        [[maybe_unused]] const message_chat_rejected &rejected);

    void handle_client_message(std::uint32_t type, const void *data,
                               std::size_t size);

    void handle_net_event(bool from_server, engine::network::event_kind kind,
                          std::uint32_t peer, std::uint32_t type,
                          const void *data, std::size_t size);

    void handle_room_message(std::uint32_t type, const void *data,
                             std::size_t size);

    void handle_voice_chunk(const void *data, std::size_t size);
    void handle_voice_status_note(const void *data);
    [[nodiscard]] bool history_voice_available(std::uint32_t utterance) const;
    [[nodiscard]] bool history_voice_playing() const;
    [[nodiscard]] bool is_preview_resource(const resource_entry &entry) const;
    [[nodiscard]] bool listed_room_script(std::string_view name) const;
    void load_map_music(const json &item);
    void load_map_musics(const json &root);
    void load_map_scene(const json &item);
    void load_map_scenes(const json &root);
    [[nodiscard]] std::string_view load_phase_key(std::uint32_t pending) const;
    [[nodiscard]] float load_phase_target(std::uint32_t pending) const;
    [[nodiscard]] bool map_load();

    [[nodiscard]] std::optional<int>
    mirrored_index(const server_catalog_entry &entry,
                   std::span<const resource_entry> mirrored) const;

    [[nodiscard]] bool need_pending(engine::core::const_byte_span hash) const;
    void note_voice_failure();
    [[nodiscard]] bool observer_mode() const;
    [[nodiscard]] std::size_t occupied_script_slots() const;
    void offer_bot_character();
    void offer_character();

    void offer_character_data(const data::character &character_data,
                              std::uint32_t owner);

    void offer_map();
    void offer_prepared();

    [[nodiscard]] owned_resource *
    owned_add(engine::core::const_byte_span hash, std::string_view rel,
              std::string_view path, resource_kind kind, std::uint32_t owner);

    [[nodiscard]] const owned_resource *
    owned_find_hash(engine::core::const_byte_span hash) const;

    [[nodiscard]] const owned_resource *
    owned_find_rel(std::string_view rel) const;

    [[nodiscard]] bool pending_upload(std::string_view name) const;
    void play_history_voice(std::uint32_t utterance);
    [[nodiscard]] std::optional<std::shared_ptr<offer_job>> pop_done_job();
    void preload_character(session_player &player);
    void preload_map();
    void prepare_roles();
    void prune_pending_downloads();
    void publish_character_files(const data::character &character_data);
    void publish_local_room();
    void publish_prepared_roles();

    [[nodiscard]] bool publish_room_file(resource_kind kind,
                                         std::string_view rel);

    void pump_offers();
    void pump_script_uploads();
    void pump_upload_request();
    void queue_boot_hashes();
    void queue_manifest();

    void queue_offer(std::string_view rel, resource_kind kind,
                     std::uint32_t owner);

    void queue_offer_path(std::string_view rel, std::string_view path,
                          resource_kind kind, std::uint32_t owner);

    void refresh_role_previews();
    void refresh_runtime();
    void reject_unopened_room(std::uint32_t peer_id);
    void release_character(session_player &player);

    [[nodiscard]] std::string repair_inbound_text(std::uint32_t speaker,
                                                  std::string_view text) const;

    void report_catalog_state();
    void request_downloads(bool preview_only);
    void request_item_list();
    [[nodiscard]] bool request_observer();
    [[nodiscard]] bool request_role(const playable_role &role);
    void resolve_catalog_entry(const message_catalog_entry &entry);
    void resolve_character(session_player &player);
    void resolve_library_entries();
    void resolve_pending_music_paths();

    [[nodiscard]] std::string_view resource_path(std::uint32_t owner,
                                                 std::string_view rel) const;

    void restore_history(const message_history_line *lines, std::size_t count);

    [[nodiscard]] bool retain_voice_chunk(std::uint32_t utterance,
                                          std::span<const float> samples,
                                          int sample_rate, bool last);

    void retry_pending_downloads(std::uint64_t now);
    void run_load_task();

    [[nodiscard]] std::string_view
    sample_path(const session_player &player) const;

    [[nodiscard]] std::vector<play::script_entry> script_added() const;
    [[nodiscard]] std::string script_asset_path(std::string_view rel) const;
    [[nodiscard]] bool script_available() const;
    [[nodiscard]] std::uint64_t script_feedback_generation() const;
    [[nodiscard]] std::string script_feedback_text() const;
    [[nodiscard]] std::uint64_t item_feedback_generation() const;
    [[nodiscard]] std::string item_feedback_text() const;
    [[nodiscard]] item::image_upload item_image_result() const;
    [[nodiscard]] bool item_sync_pending() const;
    [[nodiscard]] bool item_image_pending() const;
    [[nodiscard]] item::admin_result item_result() const;

    [[nodiscard]] std::string item_image_path(
        const std::array<std::uint8_t, item::hash_size> &hash) const;

    [[nodiscard]] std::vector<std::string> script_library() const;
    [[nodiscard]] bool script_playing() const;
    [[nodiscard]] std::string script_playing_name() const;
    [[nodiscard]] std::vector<std::string> script_teleport_scenes() const;
    [[nodiscard]] std::uint32_t self_resource_owner() const;
    void send_admin_login(std::string_view password);
    void send_bot_add(const message_claim &claim);
    void send_bot_history_request(const play::bot_history_ref &request);
    void send_bot_list_request();
    void send_bulk(msg type, const void *data, std::size_t size);
    void send_chat(std::string_view text, data::tts_tone tone);
    void send_chat_message(const message_chat &chat);
    void send_expression(std::uint32_t index);
    void send_kick(std::uint32_t target);
    void send_move(int scene_data);
    void send_offer(const offer_job &job);
    void send_stand(std::uint32_t target);
    void send_teleport(std::uint32_t target);
    void send_upload_chunks();
    void serve_room();
    void set_error(std::string_view key);
    void set_script_feedback(std::string_view key);
    [[nodiscard]] std::vector<std::string> snapshot_boot_paths() const;

    [[nodiscard]] play::script_line
    staged_script_line(const message_script_line &message) const;

    [[nodiscard]] bool start_history_clip();
    void start_voice();
    void stop_history_voice();

    /// @throws std::bad_alloc when queueing allocates.
    void submit(assets::voice &model, std::string_view path);

    void submit_admin_login(std::string_view password);
    void submit_boot_hash(std::string_view path);
    void submit_chat(std::string_view text, data::tts_tone tone);
    void submit_expression(std::uint32_t index);

    void submit_item_action(item::action_kind kind, std::uint32_t item,
                            std::uint32_t target);

    void submit_item_create(const item::definition &entry);
    void submit_item_delete(std::uint32_t id);
    void submit_item_image(std::string_view source_path);
    void submit_item_update(const item::definition &entry);
    void submit_kick(std::uint32_t target);
    void submit_move(int scene_data);
    void submit_preset(std::size_t index);
    void submit_room_script_add(std::string_view name);
    void submit_script_add(std::string_view name);

    void submit_script_play(std::string_view name,
                            std::optional<int> teleport_scene);

    void submit_script_remove(std::string_view name);
    void submit_script_stop();
    void submit_stand(std::uint32_t target);
    void submit_teleport(std::uint32_t target);
    [[nodiscard]] std::string_view sync_asset_label() const;

    /// Queues an accepted utterance for translation and synthesis; returns the
    /// utterance the queue assigned, or zero when nothing was queued. A
    /// non-zero `utterance` pins the id the caller already reserved, so a
    /// script's synthesized voice stays inside the range its recorded voice
    /// uses and the client exempts it like a script line.
    [[nodiscard]] std::uint32_t
    synthesize(std::uint32_t speaker, std::int32_t scene, std::string_view text,
               const session_character &character_data, data::tts_tone tone,
               std::uint32_t utterance);

    [[nodiscard]] bool sync_transfer_active() const;
    void try_send_claim();
    void update_progress();
    void update_speed(std::uint64_t now);

    [[nodiscard]] bool voice_chunk_sound(const struct message_voice &message,
                                         std::size_t frame_count, bool last,
                                         std::size_t size) const;

    [[nodiscard]] bool voice_prep_gate(const session_player &player,
                                       voice_gate_block *block);

    [[nodiscard]] voice_prep_state voice_prep_progress() const;
    void voice_prep_queue();
    void voice_prep_queue_roles();
    [[nodiscard]] bool voice_prep_waiting();
    void wait_detail(char *detail, std::size_t capacity);

    void wait_progress(std::string_view &title, char *detail,
                       std::size_t capacity);

    void wait_ready();
    [[nodiscard]] assets::voice *worker();

    [[nodiscard]] session_context &context();
    [[nodiscard]] const session_context &context() const;
    [[nodiscard]] play::room_view &room_view();
    [[nodiscard]] const play::room_view &room_view() const;
    [[nodiscard]] play::room &room();
    [[nodiscard]] const play::room &room() const;

    [[nodiscard]] session_boot &boot();
    [[nodiscard]] const session_boot &boot() const;
    [[nodiscard]] session_resources &resources();
    [[nodiscard]] const session_resources &resources() const;
    [[nodiscard]] session_voice &voice();
    [[nodiscard]] const session_voice &voice() const;
    [[nodiscard]] session_bots &bots();
    [[nodiscard]] const session_bots &bots() const;
    [[nodiscard]] session_scripts &scripts();
    [[nodiscard]] const session_scripts &scripts() const;
    [[nodiscard]] session_loading &loading();
    [[nodiscard]] const session_loading &loading() const;
    [[nodiscard]] session_messages &messages();
    [[nodiscard]] const session_messages &messages() const;
    [[nodiscard]] session_commands &commands();
    [[nodiscard]] const session_commands &commands() const;
    [[nodiscard]] session_room &room_ops();
    [[nodiscard]] const session_room &room_ops() const;
    [[nodiscard]] session_net &net_ops();
    [[nodiscard]] const session_net &net_ops() const;
    [[nodiscard]] session_downloads &downloads();
    [[nodiscard]] const session_downloads &downloads() const;
    [[nodiscard]] session_load &load();
    [[nodiscard]] const session_load &load() const;
    [[nodiscard]] class voice_prep &voice_prep();
    [[nodiscard]] const class voice_prep &voice_prep() const;
    [[nodiscard]] session_messages_room &message_room();
    [[nodiscard]] const session_messages_room &message_room() const;
    [[nodiscard]] session_messages_catalog &message_catalog();
    [[nodiscard]] const session_messages_catalog &message_catalog() const;
    [[nodiscard]] session_messages_voice &message_voice();
    [[nodiscard]] const session_messages_voice &message_voice() const;
    [[nodiscard]] session_items &item_ops();
    [[nodiscard]] const session_items &item_ops() const;

  private:
    void send_ready();
    void try_send_join();
    void advance_history_voice();
    void poll_events();
    void pump_library();
    void watch_voice_failure();
    void finish_loading();
    void advance_loading(std::uint64_t now);

    struct impl;

    std::unique_ptr<impl> impl_;
};

static_assert(!std::is_base_of_v<play::driver, session>);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_H
