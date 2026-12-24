#include "manotete/game/net/session_commands.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
struct session_commands::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_commands::session_commands(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_commands::~session_commands() = default;

namespace {
/// Sends one chat message the room will publish; every utterance shares the
/// same pending flag and timeout, so two chats or presets never overlap.
/// @param chat Read-only message_chat borrowed for the call.
/// @throws std::bad_alloc when allocating, formatting or logging.
} // namespace

void session_commands::send_chat_message(const message_chat &chat) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!session_.can_speak()) {
        return;
    }

    session_.client_send(msg::Chat, &chat, sizeof(chat));
    ctx.chat_pending = true;
    ctx.chat_sent_ticks = static_cast<std::uint64_t>(SDL_GetTicks());
}

[[nodiscard]] std::uint32_t
session_commands::cooldown_remaining(std::uint64_t now_ms) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    return ctx.room->cooldown_remaining(now_ms);
}

[[nodiscard]] bool session_commands::can_speak() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.current_stage != stage::Playing || ctx.chat_pending ||
        ctx.room->observer) {
        return false;
    }

    const session_player *self = ctx.room->self();

    if (self == nullptr || self->info.in_game == 0) {
        return false;
    }

    return session_.cooldown_remaining(
               static_cast<std::uint64_t>(SDL_GetTicks())) == 0;
}

void session_commands::send_chat(std::string_view text, data::tts_tone tone) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (text.empty()) {
        return;
    }

    if (tone >= data::tts_tone::Count) {
        tone = data::tts_tone::Default;
    }

    message_chat chat{};
    wire_copy(chat.text, text);
    chat.tone = static_cast<std::uint8_t>(tone);
    send_chat_message(chat);
}

void session_commands::send_move(int scene_data) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    message_move move{};
    move.scene = scene_data;
    session_.client_send(msg::Move, &move, sizeof(move));
}

void session_commands::send_teleport(std::uint32_t target) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    message_teleport teleport{};
    teleport.target = target;
    session_.client_send(msg::Teleport, &teleport, sizeof(teleport));
}

void session_commands::send_stand(std::uint32_t target) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    message_stand stand{};
    stand.target = target;
    session_.client_send(msg::Stand, &stand, sizeof(stand));
}

void session_commands::send_expression(std::uint32_t index) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    message_expression expression_data{};
    expression_data.index = index;

    session_.client_send(msg::Expression, &expression_data,
                         sizeof(expression_data));
}

void session_commands::send_admin_login(std::string_view password) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    message_admin_login login{};
    wire_copy(login.password, password);
    session_.client_send(msg::AdminLogin, &login, sizeof(login));
}

void session_commands::send_kick(std::uint32_t target) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    message_kick kick{};
    kick.target = target;
    session_.client_send(msg::Kick, &kick, sizeof(kick));
}

[[nodiscard]] bool session_commands::observer_mode() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    return ctx.room->observer;
}

void session_commands::submit_chat(std::string_view text, data::tts_tone tone) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.send_chat(text, tone);
}

void session_commands::submit_preset(std::size_t index) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const session_player *self_player = ctx.room->self();

    if (self_player == nullptr ||
        index >= self_player->character.presets.size()) {
        return;
    }

    const play::preset &preset = self_player->character.presets.at(index);

    if (preset.text.empty()) {
        return;
    }

    message_chat chat{};
    wire_copy(chat.text, preset.text);
    chat.tone = static_cast<std::uint8_t>(data::tts_tone::Default);
    chat.preset = static_cast<std::uint8_t>(index + 1);
    chat.preset_voiced = preset.voice.empty() ? 0 : 1;
    send_chat_message(chat);
}

void session_commands::submit_move(int scene_data) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.send_move(scene_data);
}

void session_commands::submit_stand(std::uint32_t target) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.send_stand(target);
}

void session_commands::submit_expression(std::uint32_t index) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.send_expression(index);
}

void session_commands::submit_teleport(std::uint32_t target) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.send_teleport(target);
}

[[nodiscard]] bool session_commands::admin_available() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    return true;
}

void session_commands::submit_admin_login(std::string_view password) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.send_admin_login(password);
}

void session_commands::submit_kick(std::uint32_t target) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.send_kick(target);
}
} // namespace manotete::game::net
