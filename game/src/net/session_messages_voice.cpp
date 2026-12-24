#include "manotete/game/net/session_messages_voice.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <span>
#include <string>

#include "manotete/engine/media/audio.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/recording/recorder.h"

namespace manotete::game::net {
struct session_messages_voice::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_messages_voice::session_messages_voice(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_messages_voice::~session_messages_voice() = default;

namespace {
/// The rates a speech service really delivers. A chunk declaring anything else
/// would resample into a stream the listener cannot drain, or into a burst that
/// holds a voice channel no one can get rid of.
constexpr int voice_rate_floor = 3000;

constexpr int voice_rate_ceiling = 192000;

const std::int16_t *voice_samples(const void *data) {
    return std::bit_cast<const std::int16_t *>(
        std::bit_cast<std::uintptr_t>(data) + sizeof(message_voice));
}

/// A chunk is playable only when it carries the frames it declares, names a
/// real speaker and stands on a scene the map actually has.
/// @param message Borrowed message text forwarded to the log or peer.
/// @param frame_count Count or index used by frame count.
/// @param last True to enable last; false to leave it off.
/// @param size Count or index used by size.
/// @return True when the operation succeeded; false on refusal or failure.
} // namespace

[[nodiscard]] bool
session_messages_voice::voice_chunk_sound(const message_voice &message,
                                          std::size_t frame_count, bool last,
                                          std::size_t size) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (frame_count == 0 && !last) {
        return false;
    }

    if (frame_count > 0 && message.sample_rate == 0) {
        return false;
    }

    if (frame_count > 0 && (message.sample_rate < voice_rate_floor ||
                            message.sample_rate > voice_rate_ceiling)) {
        return false;
    }

    // A headless room's script voice names no local player as speaker, so
    // zero is legitimate inside the reserved utterance range.
    if ((message.speaker == 0 && message.utterance < script_utterance_base) ||
        message.scene < 0 ||
        static_cast<std::size_t>(message.scene) >=
            ctx.room->map.scenes.size()) {
        return false;
    }

    return frame_count <= (size - sizeof(message)) / sizeof(std::int16_t);
}

void session_messages_voice::handle_chat_line(const message_chat &chat) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    session_.handle_chat(chat);

    const session_player *speaker = ctx.room->player_by_id(chat.speaker);

    if (ctx.game->recordings().recorder() != nullptr && speaker != nullptr) {
        ctx.game->recordings().recorder()->capture_chat(chat,
                                                        speaker->info.scene);
    }
}

void session_messages_voice::handle_broadcast_line(
    const message_broadcast &broadcast) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const std::string text =
        session_.repair_inbound_text(0, wire_text(broadcast.text));

    if (text.empty()) {
        return;
    }

    play::room::handle_broadcast(session_.room(), text);

    if (ctx.game->recordings().recorder() != nullptr) {
        ctx.game->recordings().recorder()->capture_broadcast(broadcast);
    }
}

void session_messages_voice::handle_voice_chunk(const void *data,
                                                std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const auto *message = static_cast<const message_voice *>(data);
    const std::size_t frame_count = message->frame_count;
    const bool last = (message->flags & voice_flag_last) != 0;

    // A script's voice belongs to no player position: every listener hears
    // it where it stands, although the host synthesizes it in its own
    // scene.
    const bool script_voice = message->utterance >= script_utterance_base;

    if (!session_.voice_chunk_sound(*message, frame_count, last, size)) {
        return;
    }

    engine::media::clip clip;

    if (ctx.game->recordings().recorder() != nullptr) {
        ctx.game->recordings().recorder()->capture_voice(
            *message, frame_count > 0 ? voice_samples(data) : nullptr,
            frame_count);
    }

    if (frame_count > 0) {
        try {
            clip = engine::media::audio::from_pcm16(
                voice_samples(data), frame_count,
                static_cast<int>(message->sample_rate));
        } catch (const std::exception &) {
            return;
        }
    }

    const bool within_budget = session_.retain_voice_chunk(
        message->utterance, std::span<const float>(clip.samples),
        static_cast<int>(message->sample_rate), last);

    // A stream the client already stopped keeping is not sounded either: one
    // runaway utterance cannot then fill the audio channel as it filled the
    // cache.
    if (!within_budget) {
        return;
    }

    if (!script_voice && frame_count > 0 &&
        ctx.room->player_by_id(message->speaker) == nullptr) {
        return;
    }

    // -1 is the wire contract value for "no scene".
    std::optional<std::int32_t> scene;

    if (message->scene >= 0) {
        scene = message->scene;
    }

    if (script_voice) {
        scene = ctx.room->current_scene().value_or(0);
    }

    if (!scene.has_value() ||
        static_cast<std::size_t>(*scene) >= ctx.room->map.scenes.size()) {
        return;
    }

    const session_scene &source =
        ctx.room->map.scenes.at(static_cast<std::size_t>(*scene));

    // A script voice echoes with the map scene its script entry binds, which
    // only the staged line carries; the listener's own scene says nothing
    // about the story's room, and a chunk whose line has already moved on
    // echoes nowhere.
    const bool script_echo =
        ctx.room->script.active &&
        message->utterance == ctx.room->script.line.utterance &&
        ctx.room->script.line.echo;

    const bool indoor_echo = script_voice ? script_echo : source.indoor_echo;

    const engine::media::voice_pose source_pose = {
        .position = source.position,
        .context = play::pack_voice_context(
            {.scene = scene, .indoor_echo = indoor_echo}),
    };

    ctx.game->audio()->append_voice(message->speaker, message->utterance, clip,
                                    source_pose, last, ctx.game->session());
}

void session_messages_voice::handle_voice_status_note(const void *data) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const auto *message = static_cast<const message_voice_status *>(data);

    // A headless room has no local player, so a script utterance it
    // synthesizes is announced with speaker 0; while a playback runs the room
    // itself is the speaker, and its status must still reach the dialog.
    const bool script_note = ctx.room->script.active && message->speaker == 0;

    if (!script_note && (message->speaker == 0 ||
                         ctx.room->player_by_id(message->speaker) == nullptr)) {
        return;
    }

    if (message->phase >
            static_cast<std::uint32_t>(voice_status_phase::Synthesizing) ||
        message->scene < 0 ||
        static_cast<std::size_t>(message->scene) >=
            ctx.room->map.scenes.size()) {
        return;
    }

    if (ctx.game->recordings().recorder() != nullptr) {
        ctx.game->recordings().recorder()->capture_voice_status(*message);
    }

    ctx.room->voice_status.speaker = message->speaker;
    ctx.room->voice_status.scene = message->scene;

    ctx.room->voice_status.phase =
        static_cast<voice_status_phase>(message->phase);
}

void session_messages_voice::handle_chat_message(std::uint32_t type,
                                                 const void *data,
                                                 std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    switch (type) {
    case static_cast<std::uint32_t>(msg::Chat):
        session_.handle_chat_line(*static_cast<const message_chat *>(data));

        break;

    case static_cast<std::uint32_t>(msg::Broadcast):
        session_.handle_broadcast_line(
            *static_cast<const message_broadcast *>(data));

        break;

    case static_cast<std::uint32_t>(msg::Voice):
        session_.handle_voice_chunk(data, size);

        break;

    case static_cast<std::uint32_t>(msg::VoiceStatus):
        session_.handle_voice_status_note(data);

        break;

    default:
        break;
    }
}
} // namespace manotete::game::net
