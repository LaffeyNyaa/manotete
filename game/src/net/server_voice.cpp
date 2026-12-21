#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"
#include "manotete/game/text/language.h"

namespace manotete::game::net {
namespace {
/// Collects the glossary terms that appear in `text`.
std::vector<data::term> match_terms(std::string_view text,
                                    const std::vector<data::term> &terms) {
    std::vector<data::term> matched;

    std::ranges::copy_if(terms, std::back_inserter(matched),
                         [text](const data::term &term_data) {
                             return !term_data.source.empty() &&
                                    text.find(term_data.source) !=
                                        std::string_view::npos;
                         });

    return matched;
}

/// The samples one paced chunk carries: enough audio for one pacing interval,
/// and at least one so a very low sample rate still makes progress.
std::uint32_t chunk_frames(const preset_voice &voice) {
    if (voice.sample_rate == 0) {
        return 1;
    }

    const std::uint32_t frames =
        voice.sample_rate / (1000U / preset_voice_chunk_ms);

    return std::max<std::uint32_t>(frames, 1);
}

/// Closes a stream that a newer utterance or a departed speaker cut short, so
/// the client ends the partial utterance rather than wait for a last chunk.
void stop_preset_stream(server_state &state, const preset_voice &voice) {
    server_detail::broadcast_voice_pcm(state, voice.speaker, voice.scene,
                                       voice.sample_rate, nullptr, 0,
                                       voice.utterance, true);
}

/// The tracked stream for one utterance, or null once it left the table.
server_voice_stream *voice_stream_find(server_state &state,
                                       std::uint32_t utterance) {
    for (server_voice_stream &stream : state.voice_streams) {
        if (stream.utterance == utterance) {
            return &stream;
        }
    }

    return nullptr;
}

/// Adds one record, dropping the oldest when the table is full, so a room that
/// keeps speaking never grows its wait bookkeeping without bound.
void voice_stream_store(server_state &state,
                        const server_voice_stream &record) {
    if (state.voice_streams.size() >= server_voice_stream_limit) {
        state.voice_streams.erase(state.voice_streams.begin());
    }

    state.voice_streams.push_back(record);
}
} // namespace

namespace server_detail {
std::uint32_t synthesize(session &session_data, std::uint32_t speaker,
                         std::int32_t scene, std::string_view text,
                         const session_character &character_data,
                         data::tts_tone tone, std::uint32_t utterance) {
    std::string_view language = text::guess_language(text);
    std::string_view target_language;
    std::vector<data::term> terms;

    if (session_data.voice_translation &&
        character_data.speech_language > data::tts_language::Original &&
        character_data.speech_language < data::tts_language::Count) {
        const std::string_view code =
            data::tts_code(character_data.speech_language);

        if (language != code) {
            const std::optional<std::string_view> name =
                data::tts_name(character_data.speech_language);

            language = code;
            target_language = name ? *name : code;
            terms = match_terms(text, character_data.terms);
        }
    }

    return session_data.voice->enqueue({
        .speaker = speaker,
        .scene = scene,
        .text = std::string(text),
        .speaker_path = character_data.voice,
        .language = std::string{language},

        .target_language = std::string{target_language},

        .reference_id = character_data.fish_audio_voice,
        .terms = terms,
        .tone = tone,
        .utterance = utterance,
    });
}

void start_preset_voice(server_state &state, const voice_stream_id &line,
                        std::string_view path) {
    auto voice = std::make_shared<preset_voice>();
    voice->speaker = line.speaker;
    voice->scene = line.scene;
    voice->utterance = line.utterance;

    const std::uint32_t speaker = line.speaker;

    {
        const std::scoped_lock lock(state.preset_mutex);

        // A newer utterance owns the speaker now; its predecessor neither
        // starts another stream nor keeps decoding, and a worker already
        // running must not publish the result either.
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

    // The task pool copies and destroys a submitted closure on a worker where
    // nothing may throw, so the path travels as shared storage.
    auto want_path = std::make_shared<std::string>(path);

    const bool submitted = state.owner->hashes->submit({
        .work =
            [room, voice, want_path] {
                // The worker thread has no caller to unwind into, so nothing
                // it runs may escape here; a dropped job leaves the preset
                // unpublished, the way a decode failure already does.
                try {
                    {
                        const std::scoped_lock lock(room->preset_mutex);

                        const auto live =
                            std::ranges::find(room->preset_pending, voice);

                        if (live == room->preset_pending.end()) {
                            return;
                        }
                    }

                    try {
                        const engine::media::clip clip =
                            engine::media::decode(*want_path);

                        std::vector<std::int16_t> samples =
                            engine::media::to_pcm16(clip);

                        if (clip.sample_rate > 0) {
                            voice->sample_rate =
                                static_cast<std::uint32_t>(clip.sample_rate);
                        }

                        // The whole recorded file is local at this point, so
                        // it measures as the utterance's single first block:
                        // one fixed gain then scales every chunk the room is
                        // sent, putting the preset in the same loudness band
                        // as a synthesized utterance while recording and
                        // export inherit the broadcast bytes unchanged.
                        engine::media::voice_loudness_lock loudness;

                        engine::media::normalize_voice_chunk(
                            loudness, samples, voice->sample_rate, true);

                        voice->samples = std::move(samples);
                    } catch (const std::exception &) {
                        voice->failed = true;
                    }

                    if (voice->samples.empty() || voice->sample_rate == 0) {
                        voice->failed = true;
                    }

                    const std::scoped_lock lock(room->preset_mutex);

                    const std::size_t pending = room->preset_pending.size();

                    std::erase_if(
                        room->preset_pending,
                        [&voice](const std::shared_ptr<preset_voice> &entry) {
                            return entry.get() == voice.get();
                        });

                    if (room->preset_pending.size() == pending ||
                        voice->failed || voice->cancelled) {
                        return;
                    }

                    room->preset_done.push_back(voice);
                } catch (...) {
                    // A log call could itself throw on this worker, so the
                    // voice records the drop instead.
                    voice->failed = true;
                }
            },
        .discard = {},
    });

    if (!submitted) {
        const std::scoped_lock lock(state.preset_mutex);

        std::erase_if(state.preset_pending,
                      [&voice](const std::shared_ptr<preset_voice> &entry) {
                          return entry.get() == voice.get();
                      });
    }
}

void cancel_preset_voice(server_state &state, std::uint32_t speaker) {
    {
        const std::scoped_lock lock(state.preset_mutex);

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

    std::ranges::copy_if(
        state.preset_streams, std::back_inserter(stopped),
        [speaker](const std::shared_ptr<preset_voice> &stream) {
            return stream->speaker == speaker;
        });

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
        const std::scoped_lock lock(state.preset_mutex);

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
            state.preset_streams.at(index);

        // A computer player is not a peer, so its own membership keeps the
        // stream alive: checking only peers cut every bot's preset recording
        // off on the update right after it started. A script stream belongs to
        // the room rather than to a player, and a headless room has no local
        // player at all, so cutting it on its speaker id would silence every
        // recorded script voice there.
        if (voice->utterance < script_utterance_base &&
            peer_find(state, voice->speaker) == nullptr &&
            bot_find(state, voice->speaker) == nullptr) {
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

            const std::span<const std::int16_t> samples{voice->samples};

            const std::span<const std::int16_t> chunk =
                samples.subspan(offset, count);

            broadcast_voice_pcm(state, voice->speaker, voice->scene,
                                voice->sample_rate, chunk.data(), count,
                                voice->utterance, last);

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

void voice_stream_publish(server_state &state, const voice_stream_id &line,
                          std::uint64_t now) {
    if (line.utterance == 0) {
        return;
    }

    // The room stops a speaker's previous utterance the way the dialog does,
    // so a wait on that one must resolve the moment this one publishes.
    std::erase_if(state.voice_streams,
                  [speaker = line.speaker](const server_voice_stream &stream) {
                      return stream.speaker == speaker;
                  });

    server_voice_stream record;

    record.utterance = line.utterance;
    record.speaker = line.speaker;
    record.scene = line.scene;
    record.started_ticks = now;
    record.last_chunk_ticks = now;
    record.projected_end_ticks = now;

    voice_stream_store(state, record);
}

void voice_stream_note_chunk(server_state &state, const voice_stream_id &line,
                             const voice_chunk_shape &chunk,
                             std::uint64_t now) {
    if (line.utterance == 0) {
        return;
    }

    server_voice_stream *stream = voice_stream_find(state, line.utterance);

    // A chunk that arrives without a publish still starts a record: a stream
    // the bot knows about must resolve even if the publish raced it away.
    if (stream == nullptr) {
        server_voice_stream record;

        record.utterance = line.utterance;
        record.speaker = line.speaker;
        record.scene = line.scene;
        record.started_ticks = now;
        record.last_chunk_ticks = now;
        record.projected_end_ticks = now;

        voice_stream_store(state, record);

        stream = voice_stream_find(state, line.utterance);
    }

    // Rounded up, because a fraction of a millisecond lost per chunk would
    // accumulate into a projected end that drifts ahead of the real audio and
    // lets the bot speak over its last words.
    const std::uint64_t duration =
        chunk.sample_rate != 0
            ? ((static_cast<std::uint64_t>(chunk.frame_count) * 1000U) +
               chunk.sample_rate - 1U) /
                  chunk.sample_rate
            : 0U;

    // The client queues a speaker's chunks in arrival order, so a chunk that
    // arrives ahead of the projected end extends it by its own duration and
    // one that already fell behind starts at `now`.
    stream->projected_end_ticks =
        std::max(stream->projected_end_ticks, now) + duration;

    stream->last_chunk_ticks = now;
    stream->chunk_seen = stream->chunk_seen || chunk.frame_count != 0;
    stream->terminal_seen = stream->terminal_seen || chunk.last;
}

std::optional<std::uint64_t> voice_stream_finished_at(server_state &state,
                                                      std::uint32_t utterance) {
    const auto now = static_cast<std::uint64_t>(SDL_GetTicks());

    server_voice_stream *stream = voice_stream_find(state, utterance);

    // A stream the table no longer holds has no audio left to play, so the
    // bot may speak immediately.
    if (stream == nullptr) {
        return now;
    }

    if (stream->finished_ticks == 0) {
        if (stream->terminal_seen) {
            if (now < stream->projected_end_ticks) {
                return std::nullopt;
            }

            stream->finished_ticks = stream->projected_end_ticks;
        } else if (stream->chunk_seen) {
            // The closing chunk still travels through the pipeline while the
            // last samples play, so the stream counts as drained only after
            // its projected end and a silent stall. A stream that stopped
            // publishing mid-utterance therefore still finishes.
            if (now < stream->projected_end_ticks ||
                now - stream->last_chunk_ticks < server_voice_stall_ms) {
                return std::nullopt;
            }

            stream->finished_ticks = now;
        } else {
            // The pipeline pushes a closing chunk even for a request it never
            // streamed, so no chunk at all can only be a lost stream, and a
            // wait on it must not hang forever.
            if (now - stream->started_ticks < server_voice_start_timeout_ms) {
                return std::nullopt;
            }

            // A script line whose recorded voice never started silently
            // stretches the playback by the whole wait, so the room log says
            // why the story slowed down.
            if (utterance >= script_utterance_base) {
                engine::core::log_warning(
                    engine::i18n::key::logScriptVoiceStalled,
                    static_cast<unsigned long long>(now -
                                                    stream->started_ticks));
            }

            stream->finished_ticks = now;
        }
    }

    return stream->finished_ticks + server_voice_tail_margin_ms;
}

void voice_stream_forget_speaker(server_state &state, std::uint32_t speaker) {
    std::erase_if(state.voice_streams,
                  [speaker](const server_voice_stream &stream) {
                      return stream.speaker == speaker;
                  });
}
} // namespace server_detail
} // namespace manotete::game::net
