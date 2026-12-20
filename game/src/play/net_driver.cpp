#include "manotete/game/play/net_driver.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/net/session.h"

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
    return impl_->session->cooldown_remaining(now_ms);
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
    net::wire_copy(message.text, text);

    net::client_send(*impl_->session, net::msg::Broadcast, &message,
                     sizeof(message));
}

bool net_driver::bots_available() const { return impl_->session->bots_enabled; }

void net_driver::request_bot_list() {
    net::send_bot_list_request(*impl_->session);
}

void net_driver::submit_bot_add(const net::playable_role &role) {
    net::send_bot_add(*impl_->session, net::claim_of(role));

    // A room without its own role list cannot provide this character itself,
    // so the acceptance must know which local character to publish from this
    // machine.
    if (!impl_->session->host_characters) {
        impl_->session->bot_offer_pending = role.id;
    }
}

void net_driver::request_bot_history(const bot_history_ref &request) {
    net::send_bot_history_request(*impl_->session, request);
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
} // namespace manotete::game::play
