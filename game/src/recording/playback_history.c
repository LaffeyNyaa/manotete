#include "manotete/game/recording/playback_history.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/playback_output.h"

struct mano_playback_history {
    mano_task_pool_t *workers;
    mano_audio_t *audio;
    char *directory;
    mano_voice_decode_sink_t *sink;
    const mano_replay_source_t *source;
    uint64_t epoch;
    uint32_t utterance;
    uint64_t end_ms;
    bool playing;
    bool loading;
    char owner;
};

static void history_finish(mano_playback_history_t *history) {
    bool active =
        history->playing || history->loading || history->utterance != 0U;

    ++history->epoch;
    history->playing = false;
    history->loading = false;
    history->utterance = 0U;
    history->end_ms = 0U;

    if (active) {
        mano_playback_output_stop_owner_voices(history->audio, &history->owner);
    }
}

static bool history_start_clip(mano_playback_history_t *history,
                               const mano_clip_t *clip, uint64_t now) {
    if (!mano_playback_output_append_history_voice(history->audio, clip,
                                                   &history->owner)) {
        return false;
    }

    size_t count = mano_clip_sample_count(clip);
    int rate = mano_clip_sample_rate(clip);

    uint64_t duration =
        rate > 0 ? (uint64_t)count * 1000U / (uint64_t)rate : 1U;

    history->loading = false;
    history->end_ms = now + (duration > 0U ? duration : 1U);
    return true;
}

static bool history_available_utterance(const mano_replay_source_t *source,
                                        uint32_t utterance) {
    if (source == NULL || utterance == 0U) {
        return false;
    }

    size_t index = SIZE_MAX;

    for (size_t i = 0U; i < source->utterance_event_count; ++i) {
        if (source->utterance_events[i] == utterance) {
            index = source->utterance_event_indices[i];
            break;
        }
    }

    if (index >= source->event_count) {
        return false;
    }

    for (size_t i = 0U; i < source->available_utterance_count; ++i) {
        if (source->available_utterances[i] == utterance) {
            return true;
        }
    }

    return false;
}

mano_playback_history_t *
mano_playback_history_create(mano_task_pool_t *workers, mano_audio_t *audio,
                             const char *directory, size_t directory_size,
                             mano_voice_decode_sink_t *sink) {
    if (workers == NULL || sink == NULL) {
        return NULL;
    }

    mano_playback_history_t *history = calloc(1U, sizeof(*history));

    if (history == NULL) {
        return NULL;
    }

    history->workers = workers;
    history->audio = audio;
    history->sink = sink;
    history->directory = malloc(directory_size + 1U);

    if (history->directory == NULL) {
        free(history);
        return NULL;
    }

    memcpy(history->directory, directory, directory_size);
    history->directory[directory_size] = '\0';
    return history;
}

void mano_playback_history_destroy(mano_playback_history_t *history) {
    if (history == NULL) {
        return;
    }

    history_finish(history);
    free(history->directory);
    free(history);
}

void mano_playback_history_attach(mano_playback_history_t *history,
                                  const mano_replay_source_t *source) {
    if (history == NULL) {
        return;
    }

    history_finish(history);
    history->source = source;
}

bool mano_playback_history_available(const mano_playback_history_t *history,
                                     uint32_t utterance) {
    return history != NULL &&
           history_available_utterance(history->source, utterance);
}

void mano_playback_history_play(mano_playback_history_t *history,
                                uint32_t utterance) {
    if (history == NULL) {
        return;
    }

    history_finish(history);

    if (!history_available_utterance(history->source, utterance)) {
        return;
    }

    size_t index = SIZE_MAX;

    for (size_t i = 0U; i < history->source->utterance_event_count; ++i) {
        if (history->source->utterance_events[i] == utterance) {
            index = history->source->utterance_event_indices[i];
            break;
        }
    }

    const char *file = history->source->events[index].voice.file;

    if (file == NULL) {
        return;
    }

    mano_text_result_t path = mano_definition_voice_path(
        history->directory, strlen(history->directory), file, strlen(file));

    if (path.status != MANO_OK) {
        return;
    }

    history->utterance = utterance;
    history->playing = true;
    history->loading = false;
    history->end_ms = 0U;

    const mano_clip_t *cached =
        mano_voice_clip_cache_find(mano_voice_decode_sink_cache(history->sink),
                                   path.text, strlen(path.text));

    if (cached != NULL) {
        if (!history_start_clip(history, cached, (uint64_t)SDL_GetTicks())) {
            history_finish(history);
        }

        free(path.text);
        return;
    }

    history->loading = true;

    if (!mano_playback_decode_submit(
            history->sink, history->workers, 0U, history->epoch, path.text,
            strlen(path.text), false, 0U, true, utterance)) {
        history_finish(history);
    }

    free(path.text);
}

void mano_playback_history_stop(mano_playback_history_t *history) {
    if (history != NULL) {
        history_finish(history);
    }
}

bool mano_playback_history_playing(const mano_playback_history_t *history) {
    return history != NULL && history->playing;
}

void mano_playback_history_accept(mano_playback_history_t *history,
                                  const mano_voice_decode_result_t *result) {
    if (history == NULL || result == NULL) {
        return;
    }

    if (result->epoch != history->epoch || !history->playing ||
        !history->loading || result->utterance != history->utterance) {
        return;
    }

    history->loading = false;

    if (!result->ok || result->clip == NULL ||
        !history_start_clip(history, result->clip, (uint64_t)SDL_GetTicks())) {
        history_finish(history);
    }
}

void mano_playback_history_advance(mano_playback_history_t *history,
                                   uint64_t now_ms) {
    if (history == NULL || !history->playing || history->loading ||
        history->end_ms == 0U || now_ms < history->end_ms) {
        return;
    }

    history_finish(history);
}
