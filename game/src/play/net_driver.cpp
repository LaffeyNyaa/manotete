#include "manotete/game/play/net_driver.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/wire_writer.h"

namespace manotete::game::play {
struct net_driver::impl {
    net::session *session = nullptr;
};

net_driver::net_driver(net::session &session)
    : impl_(std::make_unique<impl>()) {
    impl_->session = &session;
}

net_driver::~net_driver() = default;

net::session &net_driver::session() const { return *impl_->session; }

bool net_driver::observer_mode() const {
    return impl_->session->observer_mode();
}

bool net_driver::can_speak() const { return impl_->session->can_speak(); }

std::uint32_t net_driver::cooldown_remaining(std::uint64_t now_ms) const {
    return impl_->session->room().cooldown_remaining(now_ms);
}

void net_driver::submit_chat(std::string_view text, data::tts_tone tone) {
    impl_->session->submit_chat(text, tone);
}

void net_driver::submit_preset(std::size_t index) {
    impl_->session->submit_preset(index);
}

void net_driver::submit_move(int scene) { impl_->session->submit_move(scene); }

void net_driver::submit_stand(std::uint32_t target) {
    impl_->session->submit_stand(target);
}

void net_driver::submit_expression(std::uint32_t index) {
    impl_->session->submit_expression(index);
}

void net_driver::submit_teleport(std::uint32_t target) {
    impl_->session->submit_teleport(target);
}

bool net_driver::admin_available() const {
    return impl_->session->admin_available();
}

void net_driver::submit_admin_login(std::string_view password) {
    impl_->session->submit_admin_login(password);
}

void net_driver::submit_kick(std::uint32_t target) {
    impl_->session->submit_kick(target);
}

void net_driver::submit_broadcast(std::string_view text) {
    net::message_broadcast message{};
    net::wire_writer{message.text}.copy(text);
    impl_->session->client_send(net::msg::Broadcast, &message, sizeof(message));
}

bool net_driver::bots_available() const {
    return impl_->session->context().bots_enabled;
}

void net_driver::request_bot_list() { impl_->session->send_bot_list_request(); }

void net_driver::submit_bot_add(const net::playable_role &role) {
    impl_->session->send_bot_add(net::claim_of(role));

    // A room without its own role list cannot provide this character itself,
    // so the acceptance must know which local character to publish from this
    // machine.
    if (!impl_->session->uses_host_roles()) {
        impl_->session->context().bot_offer_pending = role.id;
    }
}

void net_driver::request_bot_history(const bot_history_ref &request) {
    impl_->session->send_bot_history_request(request);
}

bool net_driver::history_voice_available(std::uint32_t utterance) const {
    return impl_->session->history_voice_available(utterance);
}

void net_driver::play_history_voice(std::uint32_t utterance) {
    impl_->session->play_history_voice(utterance);
}

void net_driver::stop_history_voice() { impl_->session->stop_history_voice(); }

bool net_driver::history_voice_playing() const {
    return impl_->session->history_voice_playing();
}

bool net_driver::script_available() const {
    return impl_->session->script_available();
}

std::vector<std::string> net_driver::script_library() const {
    return impl_->session->script_library();
}

std::vector<script_entry> net_driver::script_added() const {
    return impl_->session->script_added();
}

std::vector<std::string> net_driver::script_teleport_scenes() const {
    return impl_->session->script_teleport_scenes();
}

bool net_driver::script_playing() const {
    return impl_->session->script_playing();
}

std::string net_driver::script_playing_name() const {
    return impl_->session->script_playing_name();
}

void net_driver::submit_script_add(std::string_view name) {
    impl_->session->submit_script_add(name);
}

void net_driver::submit_script_remove(std::string_view name) {
    impl_->session->submit_script_remove(name);
}

void net_driver::submit_script_play(std::string_view name,
                                    std::optional<int> teleport_scene) {
    impl_->session->submit_script_play(name, teleport_scene);
}

void net_driver::submit_script_stop() { impl_->session->submit_script_stop(); }

std::uint64_t net_driver::script_feedback_generation() const {
    return impl_->session->script_feedback_generation();
}

std::string net_driver::script_feedback_text() const {
    return impl_->session->script_feedback_text();
}

const std::vector<item::definition> &net_driver::items() const {
    return impl_->session->room().items;
}

bool net_driver::can_use_items() const {
    return impl_->session->can_use_items();
}

void net_driver::submit_item_action(item::action_kind kind, std::uint32_t item,
                                    std::uint32_t target) {
    impl_->session->submit_item_action(kind, item, target);
}

void net_driver::submit_item_create(const item::definition &entry) {
    impl_->session->submit_item_create(entry);
}

void net_driver::submit_item_update(const item::definition &entry) {
    impl_->session->submit_item_update(entry);
}

void net_driver::submit_item_delete(std::uint32_t id) {
    impl_->session->submit_item_delete(id);
}

void net_driver::submit_item_image(std::string_view source_path) {
    impl_->session->submit_item_image(source_path);
}

item::image_upload net_driver::item_image_result() const {
    return impl_->session->item_image_result();
}

bool net_driver::item_sync_pending() const {
    return impl_->session->item_sync_pending();
}

bool net_driver::item_image_pending() const {
    return impl_->session->item_image_pending();
}

item::admin_result net_driver::item_result() const {
    return impl_->session->item_result();
}

std::string net_driver::item_image_path(
    const std::array<std::uint8_t, item::hash_size> &hash) const {
    return impl_->session->item_image_path(hash);
}

std::uint64_t net_driver::item_feedback_generation() const {
    return impl_->session->item_feedback_generation();
}

std::string net_driver::item_feedback_text() const {
    return impl_->session->item_feedback_text();
}
} // namespace manotete::game::play
