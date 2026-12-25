#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/library_index.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_boot.h"
#include "manotete/game/net/session_bots.h"
#include "manotete/game/net/session_commands.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_downloads.h"
#include "manotete/game/net/session_items.h"
#include "manotete/game/net/session_load.h"
#include "manotete/game/net/session_loading.h"
#include "manotete/game/net/session_messages.h"
#include "manotete/game/net/session_messages_catalog.h"
#include "manotete/game/net/session_messages_room.h"
#include "manotete/game/net/session_messages_voice.h"
#include "manotete/game/net/session_net.h"
#include "manotete/game/net/session_resources.h"
#include "manotete/game/net/session_room.h"
#include "manotete/game/net/session_scripts.h"
#include "manotete/game/net/session_voice.h"
#include "manotete/game/net/voice_prep.h"
#include "manotete/game/play/presentation.h"

namespace manotete::game::net {
void session::advance_boot() { boot().advance_boot(); }

void session::apply_admin_result(const message_admin_result &result) {
    message_room().apply_admin_result(result);
}

void session::apply_bot_entry(const message_bot_entry &entry) {
    message_room().apply_bot_entry(entry);
}

void session::apply_bot_list(const message_bot_list &list) {
    message_room().apply_bot_list(list);
}

void session::apply_bot_result(const message_bot_result &result) {
    message_room().apply_bot_result(result);
}

void session::apply_bot_state(const message_bot_state &bot) {
    message_room().apply_bot_state(bot);
}

void session::apply_catalog_batch(const void *data, std::size_t size) {
    message_catalog().apply_catalog_batch(data, size);
}

void session::apply_catalog_end([[maybe_unused]] const void *data,
                                [[maybe_unused]] std::size_t size) {
    message_catalog().apply_catalog_end(data, size);
}

void session::apply_catalog_remove(const message_catalog_remove &remove) {
    message_catalog().apply_catalog_remove(remove);
}

void session::apply_character_json(session_player &player,
                                   const character_json &parsed) {
    load().apply_character_json(player, parsed);
}

void session::apply_chat_rejected_message(
    const message_chat_rejected &rejected) {
    message_room().apply_chat_rejected_message(rejected);
}

void session::apply_cooldown(const message_cooldown &cooldown) {
    message_room().apply_cooldown(cooldown);
}

void session::apply_cooldown_batch(const void *data, std::size_t size) {
    message_room().apply_cooldown_batch(data, size);
}

void session::apply_enter_accepted(const message_enter_accepted &accepted) {
    message_room().apply_enter_accepted(accepted);
}

void session::apply_global_music(std::uint32_t index) {
    room_ops().apply_global_music(index);
}

void session::apply_global_music_message(const message_global_music &music) {
    message_room().apply_global_music_message(music);
}

void session::apply_item_delete(const message_item_delete &remove) {
    item_ops().apply_delete(remove);
}

void session::apply_item_event(const message_item_event &event) {
    item_ops().apply_event(event);
}

void session::apply_item_list(const void *data, std::size_t size) {
    item_ops().apply_list(data, size);
}

void session::apply_item_result(const message_item_result &result) {
    item_ops().apply_result(result);
}

void session::confirm_item_sync() { item_ops().confirm_pending(); }

void session::apply_kicked([[maybe_unused]] const void *data,
                           [[maybe_unused]] std::size_t size) {
    message_room().apply_kicked(data, size);
}

void session::apply_parsed_expressions(
    const session_player &player, const character_json &parsed,
    session_character &character_data) const {
    load().apply_parsed_expressions(player, parsed, character_data);
}

void session::apply_parsed_presets(const session_player &player,
                                   const character_json &parsed,
                                   session_character &character_data) {
    load().apply_parsed_presets(player, parsed, character_data);
}

void session::apply_ping(const message_ping &ping) {
    message_room().apply_ping(ping);
}

void session::apply_reject(const message_reject &reject) {
    message_room().apply_reject(reject);
}

void session::apply_resource_part(const message_resource_part &part,
                                  const std::uint8_t *body,
                                  std::size_t body_size) {
    message_catalog().apply_resource_part(part, body, body_size);
}

void session::apply_resource_ready(const message_resource_ready &ready) {
    message_catalog().apply_resource_ready(ready);
}

void session::apply_role_denied(
    [[maybe_unused]] const message_role_denied &denied) {
    message_room().apply_role_denied(denied);
}

void session::apply_role_history(const message_history &header,
                                 const std::uint8_t *body,
                                 std::size_t body_size) {
    message_room().apply_role_history(header, body, body_size);
}

void session::apply_roles(const message_roles &payload) {
    message_room().apply_roles(payload);
}

void session::apply_roles_message(const message_roles &roles) {
    message_room().apply_roles_message(roles);
}

void session::apply_room_closed(const message_room_closed &closed) {
    message_room().apply_room_closed(closed);
}

void session::apply_room_script_list(const message_script_list &list) {
    scripts().apply_room_script_list(list);
}

void session::apply_room_script_result(const message_script_result &result) {
    scripts().apply_room_script_result(result);
}

void session::apply_room_state(const message_room_state &state) {
    room_ops().apply_room_state(state);
}

void session::apply_room_state_message(const message_room_state &room) {
    message_room().apply_room_state_message(room);
}

void session::apply_room_state_packet(const void *data, std::size_t size) {
    message_room().apply_room_state_packet(data, size);
}

void session::apply_script_line_message(const message_script_line &line) {
    message_room().apply_script_line_message(line);
}

void session::apply_script_state_message(const message_script_state &status) {
    message_room().apply_script_state_message(status);
}

void session::apply_upload_done([[maybe_unused]] const void *data,
                                [[maybe_unused]] std::size_t size) {
    message_catalog().apply_upload_done(data, size);
}

void session::apply_upload_request(const message_upload_request &request) {
    message_catalog().apply_upload_request(request);
}

void session::apply_wait_status(const message_wait_status &status) {
    message_room().apply_wait_status(status);
}

void session::apply_welcome(const message_welcome &welcome) {
    message_room().apply_welcome(welcome);
}

void session::bind_server() { boot().bind_server(); }

[[nodiscard]] std::string_view session::boot_detail_key() const {
    return boot().boot_detail_key();
}

[[nodiscard]] float session::boot_progress() const {
    return boot().boot_progress();
}

[[nodiscard]] bool session::can_speak() const { return commands().can_speak(); }

[[nodiscard]] bool session::can_use_items() const {
    return item_ops().can_act();
}

[[nodiscard]] bool session::character_load(session_player &player) {
    return load().character_load(player);
}

[[nodiscard]] std::optional<int>
session::chunk_target(engine::core::const_byte_span hash) const {
    return message_catalog().chunk_target(hash);
}

void session::clear_script_uploads() { scripts().clear_script_uploads(); }

void session::client_send(msg type, const void *data, std::size_t size) {
    messages().client_send(type, data, size);
}

void session::client_send_on(msg type, const void *data, std::size_t size,
                             std::uint32_t channel) {
    messages().client_send_on(type, data, size, channel);
}

void session::clone_host_voices() { boot().clone_host_voices(); }

void session::collect_offer(const std::shared_ptr<offer_job> &job) {
    resources().collect_offer(job);
}

void session::connect_local() { boot().connect_local(); }

[[nodiscard]] std::uint32_t
session::cooldown_remaining(std::uint64_t now_ms) const {
    return commands().cooldown_remaining(now_ms);
}

[[nodiscard]] bool session::download_active() const {
    return downloads().download_active();
}

void session::enqueue_offer(std::string_view rel, std::string path,
                            resource_kind kind, std::uint32_t owner) {
    resources().enqueue_offer(rel, std::move(path), kind, owner);
}

[[nodiscard]] std::string_view session::error_text() const {
    return room_ops().error_text();
}

[[nodiscard]] const retained_voice *
session::find_retained_voice(std::uint32_t utterance) const {
    return voice().find_retained_voice(utterance);
}

void session::format_sync_stats(char *detail, std::size_t capacity) const {
    loading().format_sync_stats(detail, capacity);
}

void session::handle_bot_entry(const message_bot_entry &entry) {
    bots().handle_bot_entry(entry);
}

void session::handle_bot_list(const message_bot_list &list) {
    bots().handle_bot_list(list);
}

void session::handle_bot_result(const message_bot_result &result) {
    bots().handle_bot_result(result);
}

void session::handle_bot_state(const message_bot_state &bot) {
    bots().handle_bot_state(bot);
}

void session::handle_broadcast_line(const message_broadcast &broadcast) {
    message_voice().handle_broadcast_line(broadcast);
}

void session::handle_build_failure(std::string_view rel,
                                   script::room_snapshot_status status) {
    scripts().handle_build_failure(rel, status);
}

[[nodiscard]] bool session::handle_catalog_room_message(std::uint32_t type,
                                                        const void *data,
                                                        std::size_t size) {
    return message_catalog().handle_catalog_room_message(type, data, size);
}

void session::handle_chat(const message_chat &chat) {
    room_ops().handle_chat(chat);
}

void session::handle_chat_line(const message_chat &chat) {
    message_voice().handle_chat_line(chat);
}

void session::handle_chat_message(std::uint32_t type, const void *data,
                                  std::size_t size) {
    message_voice().handle_chat_message(type, data, size);
}

void session::handle_chat_rejected(
    [[maybe_unused]] const message_chat_rejected &rejected) {
    room_ops().handle_chat_rejected(rejected);
}

void session::handle_client_message(std::uint32_t type, const void *data,
                                    std::size_t size) {
    messages().handle_client_message(type, data, size);
}

void session::handle_net_event(bool from_server,
                               engine::network::event_kind kind,
                               std::uint32_t peer, std::uint32_t type,
                               const void *data, std::size_t size) {
    messages().handle_net_event(from_server, kind, peer, type, data, size);
}

void session::handle_room_message(std::uint32_t type, const void *data,
                                  std::size_t size) {
    message_room().handle_room_message(type, data, size);
}

void session::handle_voice_chunk(const void *data, std::size_t size) {
    message_voice().handle_voice_chunk(data, size);
}

void session::handle_voice_status_note(const void *data) {
    message_voice().handle_voice_status_note(data);
}

[[nodiscard]] bool
session::history_voice_available(std::uint32_t utterance) const {
    return voice().history_voice_available(utterance);
}

[[nodiscard]] bool session::history_voice_playing() const {
    return voice().history_voice_playing();
}

[[nodiscard]] bool
session::is_preview_resource(const resource_entry &entry) const {
    return downloads().is_preview_resource(entry);
}

[[nodiscard]] bool session::listed_room_script(std::string_view name) const {
    return scripts().listed_room_script(name);
}

void session::load_map_music(const json &item) { load().load_map_music(item); }

void session::load_map_musics(const json &root) {
    load().load_map_musics(root);
}

void session::load_map_scene(const json &item) { load().load_map_scene(item); }

void session::load_map_scenes(const json &root) {
    load().load_map_scenes(root);
}

[[nodiscard]] std::string_view
session::load_phase_key(std::uint32_t pending) const {
    return loading().load_phase_key(pending);
}

[[nodiscard]] float session::load_phase_target(std::uint32_t pending) const {
    return loading().load_phase_target(pending);
}

[[nodiscard]] bool session::map_load() { return load().map_load(); }

[[nodiscard]] std::optional<int>
session::mirrored_index(const server_catalog_entry &entry,
                        std::span<const resource_entry> mirrored) const {
    return room_ops().mirrored_index(entry, mirrored);
}

[[nodiscard]] bool
session::need_pending(engine::core::const_byte_span hash) const {
    return downloads().need_pending(hash);
}

void session::note_voice_failure() { loading().note_voice_failure(); }

[[nodiscard]] bool session::observer_mode() const {
    return commands().observer_mode();
}

[[nodiscard]] std::size_t session::occupied_script_slots() const {
    return scripts().occupied_script_slots();
}

void session::offer_bot_character() { bots().offer_bot_character(); }

void session::offer_character() { resources().offer_character(); }

void session::offer_character_data(const data::character &character_data,
                                   std::uint32_t owner) {
    resources().offer_character_data(character_data, owner);
}

void session::offer_map() { resources().offer_map(); }

void session::offer_prepared() { resources().offer_prepared(); }

[[nodiscard]] owned_resource *
session::owned_add(engine::core::const_byte_span hash, std::string_view rel,
                   std::string_view path, resource_kind kind,
                   std::uint32_t owner) {
    return load().owned_add(hash, rel, path, kind, owner);
}

[[nodiscard]] const owned_resource *
session::owned_find_hash(engine::core::const_byte_span hash) const {
    return load().owned_find_hash(hash);
}

[[nodiscard]] const owned_resource *
session::owned_find_rel(std::string_view rel) const {
    return load().owned_find_rel(rel);
}

[[nodiscard]] bool session::pending_upload(std::string_view name) const {
    return scripts().pending_upload(name);
}
} // namespace manotete::game::net
