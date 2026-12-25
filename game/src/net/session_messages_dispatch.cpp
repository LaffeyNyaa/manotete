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
void session::play_history_voice(std::uint32_t utterance) {
    voice().play_history_voice(utterance);
}

[[nodiscard]] std::optional<std::shared_ptr<offer_job>>
session::pop_done_job() {
    return resources().pop_done_job();
}

void session::preload_character(session_player &player) {
    load().preload_character(player);
}

void session::preload_map() { load().preload_map(); }

void session::prepare_roles() { boot().prepare_roles(); }

void session::prune_pending_downloads() {
    downloads().prune_pending_downloads();
}

void session::publish_character_files(const data::character &character_data) {
    boot().publish_character_files(character_data);
}

void session::publish_local_room() { boot().publish_local_room(); }

void session::publish_prepared_roles() { boot().publish_prepared_roles(); }

[[nodiscard]] bool session::publish_room_file(resource_kind kind,
                                              std::string_view rel) {
    return boot().publish_room_file(kind, rel);
}

void session::pump_offers() { resources().pump_offers(); }

void session::pump_script_uploads() { scripts().pump_script_uploads(); }

void session::pump_upload_request() { messages().pump_upload_request(); }

void session::queue_boot_hashes() { boot().queue_boot_hashes(); }

void session::queue_manifest() { resources().queue_manifest(); }

void session::queue_offer(std::string_view rel, resource_kind kind,
                          std::uint32_t owner) {
    resources().queue_offer(rel, kind, owner);
}

void session::queue_offer_path(std::string_view rel, std::string_view path,
                               resource_kind kind, std::uint32_t owner) {
    resources().queue_offer_path(rel, path, kind, owner);
}

void session::refresh_role_previews() { room_ops().refresh_role_previews(); }

void session::refresh_runtime() { load().refresh_runtime(); }

void session::reject_unopened_room(std::uint32_t peer_id) {
    messages().reject_unopened_room(peer_id);
}

void session::release_character(session_player &player) {
    load().release_character(player);
}

[[nodiscard]] std::string
session::repair_inbound_text(std::uint32_t speaker,
                             std::string_view text) const {
    return room_ops().repair_inbound_text(speaker, text);
}

void session::report_catalog_state() { downloads().report_catalog_state(); }

void session::request_downloads(bool preview_only) {
    downloads().request_downloads(preview_only);
}

void session::request_item_list() { item_ops().request_list(); }

[[nodiscard]] bool session::request_observer() {
    return net_ops().request_observer();
}

[[nodiscard]] bool session::request_role(const playable_role &role) {
    return net_ops().request_role(role);
}

void session::resolve_catalog_entry(const message_catalog_entry &entry) {
    message_catalog().resolve_catalog_entry(entry);
}

void session::resolve_character(session_player &player) {
    load().resolve_character(player);
}

void session::resolve_library_entries() {
    downloads().resolve_library_entries();
}

void session::resolve_pending_music_paths() {
    load().resolve_pending_music_paths();
}

[[nodiscard]] std::string_view
session::resource_path(std::uint32_t owner, std::string_view rel) const {
    return resources().resource_path(owner, rel);
}

void session::restore_history(const message_history_line *lines,
                              std::size_t count) {
    room_ops().restore_history(lines, count);
}

[[nodiscard]] bool session::retain_voice_chunk(std::uint32_t utterance,
                                               std::span<const float> samples,
                                               int sample_rate, bool last) {
    return voice().retain_voice_chunk(utterance, samples, sample_rate, last);
}

void session::retry_pending_downloads(std::uint64_t now) {
    downloads().retry_pending_downloads(now);
}

void session::run_load_task() { load().run_load_task(); }

[[nodiscard]] std::string_view
session::sample_path(const session_player &player) const {
    return voice_prep().sample_path(player);
}

[[nodiscard]] std::vector<play::script_entry> session::script_added() const {
    return scripts().script_added();
}

[[nodiscard]] std::string
session::script_asset_path(std::string_view rel) const {
    return message_room().script_asset_path(rel);
}

[[nodiscard]] bool session::script_available() const {
    return scripts().script_available();
}

[[nodiscard]] std::uint64_t session::script_feedback_generation() const {
    return scripts().script_feedback_generation();
}

[[nodiscard]] std::string session::script_feedback_text() const {
    return scripts().script_feedback_text();
}

[[nodiscard]] std::vector<std::string> session::script_library() const {
    return scripts().script_library();
}

[[nodiscard]] bool session::script_playing() const {
    return scripts().script_playing();
}

[[nodiscard]] std::string session::script_playing_name() const {
    return scripts().script_playing_name();
}

[[nodiscard]] std::vector<std::string> session::script_teleport_scenes() const {
    return scripts().script_teleport_scenes();
}

[[nodiscard]] std::uint32_t session::self_resource_owner() const {
    return room_ops().self_resource_owner();
}

void session::send_admin_login(std::string_view password) {
    commands().send_admin_login(password);
}

void session::send_bot_add(const message_claim &claim) {
    bots().send_bot_add(claim);
}

void session::send_bot_history_request(const play::bot_history_ref &request) {
    bots().send_bot_history_request(request);
}

void session::send_bot_list_request() { bots().send_bot_list_request(); }

void session::send_bulk(msg type, const void *data, std::size_t size) {
    resources().send_bulk(type, data, size);
}

void session::send_chat(std::string_view text, data::tts_tone tone) {
    commands().send_chat(text, tone);
}

void session::send_chat_message(const message_chat &chat) {
    commands().send_chat_message(chat);
}

void session::send_expression(std::uint32_t index) {
    commands().send_expression(index);
}

void session::send_kick(std::uint32_t target) { commands().send_kick(target); }

void session::send_move(int scene_data) { commands().send_move(scene_data); }

void session::send_offer(const offer_job &job) { resources().send_offer(job); }

void session::send_stand(std::uint32_t target) {
    commands().send_stand(target);
}

void session::send_teleport(std::uint32_t target) {
    commands().send_teleport(target);
}

void session::send_upload_chunks() { resources().send_upload_chunks(); }

void session::serve_room() { room_ops().serve_room(); }

void session::set_error(std::string_view key) { room_ops().set_error(key); }

void session::set_script_feedback(std::string_view key) {
    scripts().set_script_feedback(key);
}

[[nodiscard]] std::vector<std::string> session::snapshot_boot_paths() const {
    return boot().snapshot_boot_paths();
}

[[nodiscard]] play::script_line
session::staged_script_line(const message_script_line &message) const {
    return message_room().staged_script_line(message);
}

[[nodiscard]] bool session::start_history_clip() {
    return voice().start_history_clip();
}

void session::start_voice() { boot().start_voice(); }

void session::stop_history_voice() { voice().stop_history_voice(); }

void session::submit(assets::voice &model, std::string_view path) {
    voice_prep().submit(model, path);
}

void session::submit_admin_login(std::string_view password) {
    commands().submit_admin_login(password);
}

void session::submit_boot_hash(std::string_view path) {
    boot().submit_boot_hash(path);
}

void session::submit_chat(std::string_view text, data::tts_tone tone) {
    commands().submit_chat(text, tone);
}

void session::submit_expression(std::uint32_t index) {
    commands().submit_expression(index);
}

void session::submit_item_action(item::action_kind kind, std::uint32_t item,
                                 std::uint32_t target) {
    item_ops().submit_action(kind, {.item = item, .target = target});
}

void session::submit_item_create(const item::definition &entry) {
    item_ops().submit_create(entry);
}

void session::submit_item_update(const item::definition &entry) {
    item_ops().submit_update(entry);
}

void session::submit_item_delete(std::uint32_t id) {
    item_ops().submit_delete(id);
}

void session::submit_item_image(std::string_view source_path) {
    item_ops().submit_image(source_path);
}

[[nodiscard]] std::uint64_t session::item_feedback_generation() const {
    return item_ops().feedback_generation();
}

[[nodiscard]] std::string session::item_feedback_text() const {
    return item_ops().feedback_text();
}

[[nodiscard]] item::image_upload session::item_image_result() const {
    return item_ops().image_result();
}

[[nodiscard]] bool session::item_sync_pending() const {
    return item_ops().sync_pending();
}

[[nodiscard]] bool session::item_image_pending() const {
    return item_ops().image_pending();
}

[[nodiscard]] item::admin_result session::item_result() const {
    return item_ops().admin_result();
}

[[nodiscard]] std::string session::item_image_path(
    const std::array<std::uint8_t, item::hash_size> &hash) const {
    return item_ops().image_path(hash);
}

void session::submit_kick(std::uint32_t target) {
    commands().submit_kick(target);
}

void session::submit_move(int scene_data) {
    commands().submit_move(scene_data);
}

void session::submit_preset(std::size_t index) {
    commands().submit_preset(index);
}

void session::submit_room_script_add(std::string_view name) {
    scripts().submit_room_script_add(name);
}

void session::submit_script_add(std::string_view name) {
    scripts().submit_script_add(name);
}

void session::submit_script_play(std::string_view name,
                                 std::optional<int> teleport_scene) {
    scripts().submit_script_play(name, teleport_scene);
}

void session::submit_script_remove(std::string_view name) {
    scripts().submit_script_remove(name);
}

void session::submit_script_stop() { scripts().submit_script_stop(); }

void session::submit_stand(std::uint32_t target) {
    commands().submit_stand(target);
}

void session::submit_teleport(std::uint32_t target) {
    commands().submit_teleport(target);
}

[[nodiscard]] std::string_view session::sync_asset_label() const {
    return loading().sync_asset_label();
}

[[nodiscard]] bool session::sync_transfer_active() const {
    return loading().sync_transfer_active();
}

void session::try_send_claim() { net_ops().try_send_claim(); }

void session::update_progress() { loading().update_progress(); }

void session::update_speed(std::uint64_t now) { loading().update_speed(now); }

[[nodiscard]] bool
session::voice_chunk_sound(const struct message_voice &message,
                           std::size_t frame_count, bool last,
                           std::size_t size) const {
    return this->message_voice().voice_chunk_sound(message, frame_count, last,
                                                   size);
}

[[nodiscard]] bool session::voice_prep_gate(const session_player &player,
                                            voice_gate_block *block) {
    return voice_prep().voice_prep_gate(player, block);
}

[[nodiscard]] voice_prep_state session::voice_prep_progress() const {
    return voice_prep().voice_prep_progress();
}

void session::voice_prep_queue() { voice_prep().voice_prep_queue(); }

void session::voice_prep_queue_roles() {
    voice_prep().voice_prep_queue_roles();
}

[[nodiscard]] bool session::voice_prep_waiting() {
    return voice_prep().voice_prep_waiting();
}

void session::wait_detail(char *detail, std::size_t capacity) {
    loading().wait_detail(detail, capacity);
}

void session::wait_progress(std::string_view &title, char *detail,
                            std::size_t capacity) {
    loading().wait_progress(title, detail, capacity);
}

void session::wait_ready() { boot().wait_ready(); }

[[nodiscard]] assets::voice *session::worker() { return voice_prep().worker(); }
} // namespace manotete::game::net
