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
#include "manotete/game/net/session_messages_internal.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/recording/recorder.h"

namespace manotete::game::net {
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
bool voice_chunk_sound(const session &session_data,
                       const message_voice &message, std::size_t frame_count,
                       bool last, std::size_t size) {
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
            session_data.map.scenes.size()) {
        return false;
    }

    return frame_count <= (size - sizeof(message)) / sizeof(std::int16_t);
}

void handle_chat_line(session &session_data, const message_chat &chat) {
    handle_chat(session_data, chat);

    const session_player *speaker = session_data.player_by_id(chat.speaker);

    if (session_data.game->recorder != nullptr && speaker != nullptr) {
        session_data.game->recorder->capture_chat(chat, speaker->info.scene);
    }
}

void handle_broadcast_line(session &session_data,
                           const message_broadcast &broadcast) {
    const std::string text =
        repair_inbound_text(session_data, 0, wire_text(broadcast.text));

    if (text.empty()) {
        return;
    }

    play::handle_broadcast(session_data, text);

    if (session_data.game->recorder != nullptr) {
        session_data.game->recorder->capture_broadcast(broadcast);
    }
}

void handle_voice_chunk(session &session_data, const void *data,
                        std::size_t size) {
    const auto *message = static_cast<const message_voice *>(data);
    const std::size_t frame_count = message->frame_count;
    const bool last = (message->flags & voice_flag_last) != 0;

    // A script's voice belongs to no player position: every listener hears
    // it where it stands, although the host synthesizes it in its own
    // scene.
    const bool script_voice = message->utterance >= script_utterance_base;

    if (!voice_chunk_sound(session_data, *message, frame_count, last, size)) {
        return;
    }

    engine::media::clip clip;

    if (session_data.game->recorder != nullptr) {
        session_data.game->recorder->capture_voice(
            *message, frame_count > 0 ? voice_samples(data) : nullptr,
            frame_count);
    }

    if (frame_count > 0) {
        try {
            clip = engine::media::from_pcm16(
                voice_samples(data), frame_count,
                static_cast<int>(message->sample_rate));
        } catch (const std::exception &) {
            return;
        }
    }

    const bool within_budget = retain_voice_chunk(
        session_data, message->utterance, std::span<const float>(clip.samples),
        static_cast<int>(message->sample_rate), last);

    // A stream the client already stopped keeping is not sounded either: one
    // runaway utterance cannot then fill the audio channel as it filled the
    // cache.
    if (!within_budget) {
        return;
    }

    if (!script_voice && frame_count > 0 &&
        session_data.player_by_id(message->speaker) == nullptr) {
        return;
    }

    // -1 is the wire contract value for "no scene".
    std::optional<std::int32_t> scene;

    if (message->scene >= 0) {
        scene = message->scene;
    }

    if (script_voice) {
        scene = session_data.current_scene().value_or(0);
    }

    if (!scene.has_value() ||
        static_cast<std::size_t>(*scene) >= session_data.map.scenes.size()) {
        return;
    }

    const session_scene &source =
        session_data.map.scenes.at(static_cast<std::size_t>(*scene));

    // A script voice echoes with the map scene its script entry binds, which
    // only the staged line carries; the listener's own scene says nothing
    // about the story's room, and a chunk whose line has already moved on
    // echoes nowhere.
    const bool script_echo =
        session_data.script.active &&
        message->utterance == session_data.script.line.utterance &&
        session_data.script.line.echo;

    const bool indoor_echo = script_voice ? script_echo : source.indoor_echo;

    const engine::media::voice_pose source_pose = {
        .position = source.position,
        .context = play::pack_voice_context(
            {.scene = scene, .indoor_echo = indoor_echo}),
    };

    session_data.game->audio->append_voice(message->speaker, message->utterance,
                                           clip, source_pose, last,
                                           session_data.game->session.get());
}

void handle_voice_status_note(session &session_data, const void *data) {
    const auto *message = static_cast<const message_voice_status *>(data);

    // A headless room has no local player, so a script utterance it
    // synthesizes is announced with speaker 0; while a playback runs the room
    // itself is the speaker, and its status must still reach the dialog.
    const bool script_note =
        session_data.script.active && message->speaker == 0;

    if (!script_note &&
        (message->speaker == 0 ||
         session_data.player_by_id(message->speaker) == nullptr)) {
        return;
    }

    if (message->phase >
            static_cast<std::uint32_t>(voice_status_phase::Synthesizing) ||
        message->scene < 0 ||
        static_cast<std::size_t>(message->scene) >=
            session_data.map.scenes.size()) {
        return;
    }

    if (session_data.game->recorder != nullptr) {
        session_data.game->recorder->capture_voice_status(*message);
    }

    session_data.voice_status.speaker = message->speaker;
    session_data.voice_status.scene = message->scene;

    session_data.voice_status.phase =
        static_cast<voice_status_phase>(message->phase);
}
} // namespace

void handle_chat_message(session &session_data, std::uint32_t type,
                         const void *data, std::size_t size) {
    switch (type) {
    case static_cast<std::uint32_t>(msg::Chat):
        handle_chat_line(session_data,
                         *static_cast<const message_chat *>(data));

        break;

    case static_cast<std::uint32_t>(msg::Broadcast):
        handle_broadcast_line(session_data,
                              *static_cast<const message_broadcast *>(data));

        break;

    case static_cast<std::uint32_t>(msg::Voice):
        handle_voice_chunk(session_data, data, size);

        break;

    case static_cast<std::uint32_t>(msg::VoiceStatus):
        handle_voice_status_note(session_data, data);

        break;

    default:
        break;
    }
}
} // namespace manotete::game::net
