#include "mano/game/net/server.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/task.h"
#include "mano/engine/media/audio.h"

#include "mano/game/data/model.h"
#include "mano/game/net/server_internal.h"
#include "mano/game/text/language.h"

namespace mano::game::net {
namespace {

/** Collects the glossary terms that appear in `text`. */
std::vector<data::term> match_terms(std::string_view text,
                                    const std::vector<data::term> &terms) {
    std::vector<data::term> matched;

    for (const data::term &term_data : terms) {
        if (!term_data.source.empty() &&
            text.find(term_data.source) != std::string_view::npos) {
            matched.push_back(term_data);
        }
    }

    return matched;
}

/** The samples one paced chunk carries: enough audio for one pacing interval,
    and at least one so a very low sample rate still makes progress. */
std::uint32_t chunk_frames(const preset_voice &voice) {
    if (voice.sample_rate == 0) {
        return 1;
    }

    const std::uint32_t frames =
        voice.sample_rate / (1000u / preset_voice_chunk_ms);

    return std::max<std::uint32_t>(frames, 1);
}

/** Closes a stream that a newer utterance or a departed speaker cut short, so
    the client ends the partial utterance rather than wait for a last chunk. */
void stop_preset_stream(server_state &state, const preset_voice &voice) {
    server_detail::broadcast_voice_pcm(state, voice.speaker, voice.scene,
                                       voice.sample_rate, nullptr, 0,
                                       voice.utterance, true);
}

} // namespace

namespace server_detail {

std::uint32_t synthesize(session &session_data, std::uint32_t speaker,
                         std::int32_t scene, const std::string &text,
                         const session_character &character_data,
                         data::tts_tone tone) {
    std::string_view language = text::guess_language(text);
    std::string_view target_language;
    std::vector<data::term> terms;

    if (session_data.voice_translation &&
        character_data.speech_language > data::tts_language::Original &&
        character_data.speech_language < data::tts_language::Count) {
        const std::string_view code{
            data::tts_code(character_data.speech_language)};

        if (language != code) {
            language = code;

            target_language = data::tts_name(character_data.speech_language);
            terms = match_terms(text, character_data.terms);
        }
    }

    return session_data.voice->enqueue(
        speaker, scene, text, character_data.voice, std::string{language},

        std::string{target_language}, terms.data(), terms.size(),
        character_data.fish_audio_voice, tone);
}

void start_preset_voice(server_state &state, std::uint32_t speaker,
                        std::int32_t scene, std::uint32_t utterance,
                        const std::string &path) {
    auto voice = std::make_shared<preset_voice>();
    voice->speaker = speaker;
    voice->scene = scene;
    voice->utterance = utterance;

    {
        const std::lock_guard<std::mutex> lock(state.preset_mutex);

        /** A newer utterance owns the speaker now; its predecessor neither
            starts another stream nor keeps decoding, and a worker already
            running must not publish the result either. */
        for (const std::shared_ptr<preset_voice> &pending :
             state.preset_pending) {
            if (pending->speaker == speaker) {
                pending->cancelled = true;
            }
        }

        std::erase_if(state.preset_pending,
                      [speaker](const std::shared_ptr<preset_voice> &pending) {
                          return pending->speaker == speaker;
                      });

        state.preset_pending.push_back(voice);
    }

    server_state *room = &state;

    const bool submitted = state.owner->hashes->submit([room, voice, path]() {
        {
            const std::lock_guard<std::mutex> lock(room->preset_mutex);

            const auto live = std::find(room->preset_pending.begin(),
                                        room->preset_pending.end(), voice);

            if (live == room->preset_pending.end()) {
                return;
            }
        }

        try {
            const engine::media::clip clip = engine::media::decode(path);

            std::vector<std::int16_t> samples = engine::media::to_pcm16(clip);

            if (clip.sample_rate > 0) {
                voice->sample_rate =
                    static_cast<std::uint32_t>(clip.sample_rate);
            }

            voice->samples = std::move(samples);
        } catch (const std::exception &) {
            voice->failed = true;
        }

        if (voice->samples.empty() || voice->sample_rate == 0) {
            voice->failed = true;
        }

        const std::lock_guard<std::mutex> lock(room->preset_mutex);

        const std::size_t pending = room->preset_pending.size();

        std::erase_if(room->preset_pending,
                      [&voice](const std::shared_ptr<preset_voice> &entry) {
                          return entry.get() == voice.get();
                      });

        if (room->preset_pending.size() == pending || voice->failed ||
            voice->cancelled) {
            return;
        }

        room->preset_done.push_back(voice);
    });

    if (!submitted) {
        const std::lock_guard<std::mutex> lock(state.preset_mutex);

        std::erase_if(state.preset_pending,
                      [&voice](const std::shared_ptr<preset_voice> &entry) {
                          return entry.get() == voice.get();
                      });
    }
}

void cancel_preset_voice(server_state &state, std::uint32_t speaker) {
    {
        const std::lock_guard<std::mutex> lock(state.preset_mutex);

        for (const std::shared_ptr<preset_voice> &pending :
             state.preset_pending) {
            if (pending->speaker == speaker) {
                pending->cancelled = true;
            }
        }

        std::erase_if(state.preset_pending,
                      [speaker](const std::shared_ptr<preset_voice> &pending) {
                          return pending->speaker == speaker;
                      });

        std::erase_if(state.preset_done,
                      [speaker](const std::shared_ptr<preset_voice> &done) {
                          return done->speaker == speaker;
                      });
    }

    std::vector<std::shared_ptr<preset_voice>> stopped;

    for (const std::shared_ptr<preset_voice> &stream : state.preset_streams) {
        if (stream->speaker == speaker) {
            stopped.push_back(stream);
        }
    }

    std::erase_if(state.preset_streams,
                  [speaker](const std::shared_ptr<preset_voice> &stream) {
                      return stream->speaker == speaker;
                  });

    for (const std::shared_ptr<preset_voice> &stream : stopped) {
        stop_preset_stream(state, *stream);
    }
}

void update_preset_voices(server_state &state) {
    while (state.owner->hashes->poll()) {
    }

    std::vector<std::shared_ptr<preset_voice>> decoded;

    {
        const std::lock_guard<std::mutex> lock(state.preset_mutex);

        while (!state.preset_done.empty()) {
            decoded.push_back(std::move(state.preset_done.front()));
            state.preset_done.pop_front();
        }
    }

    const std::uint64_t now = SDL_GetTicks();

    for (std::shared_ptr<preset_voice> &voice : decoded) {
        voice->next_ticks = now;
        state.preset_streams.push_back(std::move(voice));
    }

    for (std::size_t index = 0; index < state.preset_streams.size();) {
        const std::shared_ptr<preset_voice> &voice =
            state.preset_streams[index];

        if (peer_find(state, voice->speaker) == nullptr) {
            stop_preset_stream(state, *voice);

            state.preset_streams.erase(state.preset_streams.begin() +
                                       static_cast<std::ptrdiff_t>(index));

            continue;
        }

        const std::uint32_t frames = chunk_frames(*voice);
        bool closed = false;
        std::uint32_t sent = 0;

        while (now >= voice->next_ticks) {
            const std::size_t offset = voice->next_frame;

            const std::uint32_t count = static_cast<std::uint32_t>(
                std::min<std::size_t>(frames, voice->samples.size() - offset));

            const bool last = offset + count >= voice->samples.size();

            broadcast_voice_pcm(
                state, voice->speaker, voice->scene, voice->sample_rate,
                voice->samples.data() + offset, count, voice->utterance, last);

            voice->next_frame += count;
            voice->next_ticks += preset_voice_chunk_ms;

            if (last) {
                closed = true;
                break;
            }

            if (++sent >= preset_voice_catch_up_chunks) {
                break;
            }
        }

        if (closed) {
            state.preset_streams.erase(state.preset_streams.begin() +
                                       static_cast<std::ptrdiff_t>(index));

            continue;
        }

        ++index;
    }
}

} // namespace server_detail
} // namespace mano::game::net
