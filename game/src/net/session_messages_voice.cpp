#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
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
void handle_chat_message(session &session_data, std::uint32_t type,
                         const void *data, std::size_t size) {
    switch (type) {
    case static_cast<std::uint32_t>(msg::Chat): {
        const message_chat &chat = *static_cast<const message_chat *>(data);

        handle_chat(session_data, chat);

        const session_player *speaker = session_data.player_by_id(chat.speaker);

        if (session_data.game->recorder != nullptr && speaker != nullptr) {
            session_data.game->recorder->capture_chat(chat,
                                                      speaker->info.scene);
        }

        break;
    }

    case static_cast<std::uint32_t>(msg::Broadcast): {
        const message_broadcast &broadcast =
            *static_cast<const message_broadcast *>(data);

        const std::string text{wire_text(broadcast.text, chat_capacity)};

        if (!text.empty()) {
            play::handle_broadcast(session_data, text);

            if (session_data.game->recorder != nullptr) {
                session_data.game->recorder->capture_broadcast(broadcast);
            }
        }

        break;
    }

    case static_cast<std::uint32_t>(msg::Voice): {
        const message_voice *message = static_cast<const message_voice *>(data);
        const std::size_t frame_count = message->frame_count;
        const bool last = (message->flags & voice_flag_last) != 0;

        if ((frame_count == 0 && !last) ||
            (frame_count > 0 && message->sample_rate == 0) ||
            message->speaker == 0 || message->scene < 0 ||
            static_cast<std::size_t>(message->scene) >=
                session_data.map.scenes.size() ||
            frame_count > (size - sizeof(*message)) / sizeof(std::int16_t)) {
            return;
        }

        engine::media::clip clip;

        if (session_data.game->recorder != nullptr) {
            const std::int16_t *samples =
                frame_count > 0 ? reinterpret_cast<const std::int16_t *>(
                                      static_cast<const std::uint8_t *>(data) +
                                      sizeof(*message))
                                : nullptr;

            session_data.game->recorder->capture_voice(*message, samples,
                                                       frame_count);
        }

        if (frame_count > 0) {
            try {
                clip = engine::media::from_pcm16(
                    reinterpret_cast<const std::int16_t *>(
                        static_cast<const std::uint8_t *>(data) +
                        sizeof(*message)),
                    frame_count, static_cast<int>(message->sample_rate));
            } catch (const std::exception &) {
                return;
            }
        }

        retain_voice_chunk(session_data, message->utterance,
                           std::span<const float>(clip.samples),
                           static_cast<int>(message->sample_rate), last);

        /** A script's voice belongs to no player position: every listener hears
            it where it stands, although the host synthesizes it in its own
            scene. */
        const bool script_voice = message->utterance >= script_utterance_base;

        if (!script_voice && frame_count > 0 &&
            session_data.player_by_id(message->speaker) == nullptr) {
            return;
        }

        std::int32_t scene = message->scene;

        if (script_voice) {
            scene = std::max<std::int32_t>(session_data.current_scene(), 0);
        }

        if (static_cast<std::size_t>(scene) >= session_data.map.scenes.size()) {
            return;
        }

        const session_scene &source =
            session_data.map.scenes[static_cast<std::size_t>(scene)];

        const engine::media::voice_pose source_pose = {
            .position = source.position,
            .context = play::pack_voice_context({scene, source.indoor_echo}),
        };

        session_data.game->audio->append_voice(
            message->speaker, message->utterance, clip, source_pose, last,
            session_data.game->session.get());

        break;
    }

    case static_cast<std::uint32_t>(msg::VoiceStatus): {
        const message_voice_status *message =
            static_cast<const message_voice_status *>(data);

        if (message->speaker == 0 ||
            message->phase >
                static_cast<std::uint32_t>(voice_status_phase::Synthesizing) ||
            message->scene < 0 ||
            static_cast<std::size_t>(message->scene) >=
                session_data.map.scenes.size() ||
            session_data.player_by_id(message->speaker) == nullptr) {
            return;
        }

        if (session_data.game->recorder != nullptr) {
            session_data.game->recorder->capture_voice_status(*message);
        }

        session_data.voice_status.speaker = message->speaker;
        session_data.voice_status.scene = message->scene;

        session_data.voice_status.phase =
            static_cast<voice_status_phase>(message->phase);

        break;
    }

    default:
        break;
    }
}
} // namespace manotete::game::net
