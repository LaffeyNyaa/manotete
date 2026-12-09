#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/session.h"

namespace manotete::game::net {
namespace {

/** Sends one chat message the room will publish; every utterance shares the
    same pending flag and timeout, so two chats or presets never overlap. */
void send_chat_message(session &session_data, const message_chat &chat) {
    if (!session_data.can_speak()) {
        return;
    }

    client_send(session_data, msg::Chat, &chat, sizeof(chat));
    session_data.chat_pending = true;
    session_data.chat_sent_ticks = static_cast<std::uint64_t>(SDL_GetTicks());
}

} // namespace

std::uint32_t session::cooldown_remaining(std::uint64_t now_ms) const {
    return play::room::cooldown_remaining(now_ms);
}

bool session::can_speak() const {
    if (current_stage != stage::Playing || chat_pending || observer) {
        return false;
    }

    const session_player *self = session::self();

    if (self == nullptr || !self->info.in_game) {
        return false;
    }

    return cooldown_remaining(static_cast<std::uint64_t>(SDL_GetTicks())) == 0;
}

void session::send_chat(const std::string &text, data::tts_tone tone) {
    if (text.empty()) {
        return;
    }

    if (tone >= data::tts_tone::Count) {
        tone = data::tts_tone::Default;
    }

    message_chat chat{};
    wire_copy(chat.text, sizeof(chat.text), text);
    chat.tone = static_cast<std::uint8_t>(tone);
    send_chat_message(*this, chat);
}

void session::send_move(int scene_data) {
    message_move move;
    move.scene = scene_data;
    client_send(*this, msg::Move, &move, sizeof(move));
}

void session::send_teleport(std::uint32_t target) {
    message_teleport teleport;
    teleport.target = target;
    client_send(*this, msg::Teleport, &teleport, sizeof(teleport));
}

void session::send_stand(std::uint32_t target) {
    message_stand stand;
    stand.target = target;
    client_send(*this, msg::Stand, &stand, sizeof(stand));
}

void session::send_expression(std::uint32_t index) {
    message_expression expression_data;
    expression_data.index = index;

    client_send(*this, msg::Expression, &expression_data,
                sizeof(expression_data));
}

void session::send_admin_login(const std::string &password) {
    message_admin_login login;
    std::memset(&login, 0, sizeof(login));
    wire_copy(login.password, sizeof(login.password), password);
    client_send(*this, msg::AdminLogin, &login, sizeof(login));
}

void session::send_kick(std::uint32_t target) {
    message_kick kick;
    kick.target = target;
    client_send(*this, msg::Kick, &kick, sizeof(kick));
}

bool session::observer_mode() const { return observer; }

void session::submit_chat(std::string_view text, data::tts_tone tone) {
    send_chat(std::string(text), tone);
}

void session::submit_preset(std::size_t index) {
    const session_player *self_player = session::self();

    if (self_player == nullptr ||
        index >= self_player->character.presets.size()) {
        return;
    }

    const play::preset &preset = self_player->character.presets[index];

    if (preset.text.empty()) {
        return;
    }

    message_chat chat{};
    wire_copy(chat.text, sizeof(chat.text), preset.text);
    chat.tone = static_cast<std::uint8_t>(data::tts_tone::Default);
    chat.preset = static_cast<std::uint8_t>(index + 1);
    chat.preset_voiced = preset.voice.empty() ? 0 : 1;
    send_chat_message(*this, chat);
}

void session::submit_move(int scene_data) { send_move(scene_data); }

void session::submit_stand(std::uint32_t target) { send_stand(target); }

void session::submit_expression(std::uint32_t index) { send_expression(index); }

void session::submit_teleport(std::uint32_t target) { send_teleport(target); }

bool session::admin_available() const { return true; }

void session::submit_admin_login(std::string_view password) {
    send_admin_login(std::string(password));
}

void session::submit_kick(std::uint32_t target) { send_kick(target); }

} // namespace manotete::game::net
