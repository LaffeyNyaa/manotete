#include "manotete/game/recording/event.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/recording/event_codec.h"
#include "manotete/game/recording/recording_text.h"

#define MANO_EVENT_KIND_COUNT 9U

static const char *const event_kind_names[MANO_EVENT_KIND_COUNT] = {
    "room",        "chat",       "voice", "voiceStatus", "music",
    "scriptState", "scriptLine", "item",  "unknown",
};

static void free_text(char **text) {
    free(*text);
    *text = NULL;
}

static void destroy_actors(mano_recording_script_actor_list_t *actors) {
    for (size_t index = 0; index < actors->count; ++index) {
        free(actors->items[index].sprite);
    }

    free(actors->items);
    actors->items = NULL;
    actors->count = 0U;
    actors->capacity = 0U;
}

void mano_recording_event_destroy(mano_recording_event_t *value) {
    if (value == NULL) {
        return;
    }

    free_text(&value->chat.text);
    free_text(&value->voice.file);
    free_text(&value->script_state.name);
    free_text(&value->script_line.background);
    free_text(&value->script_line.name);
    free_text(&value->script_line.text);
    destroy_actors(&value->script_line.actors);
}

mano_status_t mano_recording_event_clone(mano_recording_event_t *out,
                                         const mano_recording_event_t *source) {
    if (out == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_recording_event_t copy = *source;
    memset(&copy.chat.text, 0, sizeof(copy.chat.text));
    memset(&copy.voice.file, 0, sizeof(copy.voice.file));
    memset(&copy.script_state.name, 0, sizeof(copy.script_state.name));

    memset(&copy.script_line.background, 0,
           sizeof(copy.script_line.background));

    memset(&copy.script_line.name, 0, sizeof(copy.script_line.name));
    memset(&copy.script_line.text, 0, sizeof(copy.script_line.text));
    memset(&copy.script_line.actors, 0, sizeof(copy.script_line.actors));

    const char *texts[6] = {
        source->chat.text,         source->voice.file,
        source->script_state.name, source->script_line.background,
        source->script_line.name,  source->script_line.text};

    char **targets[6] = {&copy.chat.text,         &copy.voice.file,
                         &copy.script_state.name, &copy.script_line.background,
                         &copy.script_line.name,  &copy.script_line.text};

    for (size_t index = 0; index < 6U; ++index) {
        if (texts[index] != NULL) {
            mano_text_result_t owned =
                mano_recording_text_copy(texts[index], strlen(texts[index]));

            if (owned.status != MANO_OK) {
                mano_recording_event_destroy(&copy);
                return owned.status;
            }

            *targets[index] = owned.text;
        }
    }

    for (size_t index = 0; index < source->script_line.actors.count; ++index) {
        const mano_recording_script_actor_event_t *item =
            &source->script_line.actors.items[index];

        const char *sprite = item->sprite != NULL ? item->sprite : "";

        mano_text_result_t owned =
            mano_recording_text_copy(sprite, strlen(sprite));

        if (owned.status != MANO_OK) {
            mano_recording_event_destroy(&copy);
            return owned.status;
        }

        if (copy.script_line.actors.count == copy.script_line.actors.capacity) {
            size_t next = copy.script_line.actors.capacity == 0U
                              ? 4U
                              : copy.script_line.actors.capacity * 2U;

            mano_recording_script_actor_event_t *items =
                realloc(copy.script_line.actors.items, next * sizeof(*items));

            if (items == NULL) {
                free(owned.text);
                mano_recording_event_destroy(&copy);
                return MANO_ERR_ALLOC;
            }

            copy.script_line.actors.items = items;
            copy.script_line.actors.capacity = next;
        }

        copy.script_line.actors.items[copy.script_line.actors.count++] =

            (mano_recording_script_actor_event_t){owned.text, item->position,
                                                  item->humanoid};
    }

    mano_recording_event_destroy(out);
    *out = copy;
    return MANO_OK;
}

void mano_recording_event_list_destroy(mano_recording_event_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0; index < list->count; ++index) {
        mano_recording_event_destroy(&list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

mano_status_t
mano_recording_event_list_push(mano_recording_event_list_t *list,
                               const mano_recording_event_t *value) {
    if (list == NULL || value == NULL) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity) {
        size_t next = list->capacity == 0U ? 16U : list->capacity * 2U;

        mano_recording_event_t *items =
            realloc(list->items, next * sizeof(*items));

        if (items == NULL) {
            return MANO_ERR_ALLOC;
        }

        list->items = items;
        list->capacity = next;
    }

    mano_recording_event_t *slot = &list->items[list->count];
    memset(slot, 0, sizeof(*slot));
    mano_status_t status = mano_recording_event_clone(slot, value);

    if (status == MANO_OK) {
        ++list->count;
    }

    return status;
}

static bool encode_chat(const mano_recording_event_t *value,
                        mano_json_t *root) {
    return mano_event_codec_set_number(root, "speaker",
                                       (double)value->chat.speaker) &&
           mano_event_codec_set_number(
               root, "scene",
               (double)(value->chat.has_scene ? value->chat.scene
                                              : MANO_NO_SCENE_JOURNAL_VALUE)) &&
           mano_event_codec_set_number(root, "utterance",
                                       (double)value->chat.utterance) &&
           mano_event_codec_set_bool(root, "preset_voiced",
                                     value->chat.preset_voiced) &&
           mano_event_codec_set_text(root, "text", value->chat.text);
}

static bool decode_chat(const mano_json_t *root, mano_recording_event_t *out) {
    if (!mano_json_has(root, "speaker", sizeof("speaker") - 1U) ||
        !mano_json_has(root, "scene", sizeof("scene") - 1U) ||
        !mano_json_has(root, "text", sizeof("text") - 1U)) {
        return false;
    }

    char *text = NULL;

    if (mano_json_fields_text_or(root, "text", sizeof("text") - 1U, &text) !=
        MANO_OK) {
        return false;
    }

    mano_recording_event_t result = {0};

    result.chat.speaker =
        mano_json_fields_uint32_or(root, "speaker", sizeof("speaker") - 1U, 0U);

    result.chat.scene =
        mano_event_codec_read_scene(root, &result.chat.has_scene);

    result.chat.utterance = mano_json_fields_uint32_or(
        root, "utterance", sizeof("utterance") - 1U, 0U);

    result.chat.preset_voiced = mano_json_fields_boolean_or(
        root, "preset_voiced", sizeof("preset_voiced") - 1U, false);

    result.chat.text = text;
    result.kind = MANO_EVENT_KIND_CHAT;
    mano_recording_event_destroy(out);
    *out = result;
    return true;
}

static bool encode_voice(const mano_recording_event_t *value,
                         mano_json_t *root) {
    return mano_event_codec_set_number(root, "speaker",
                                       (double)value->voice.speaker) &&
           mano_event_codec_set_number(
               root, "scene",
               (double)(value->voice.has_scene
                            ? value->voice.scene
                            : MANO_NO_SCENE_JOURNAL_VALUE)) &&
           mano_event_codec_set_number(root, "utterance",
                                       (double)value->voice.utterance) &&
           mano_event_codec_set_number(root, "start_ms",
                                       (double)value->voice.start_ms) &&
           mano_event_codec_set_number(root, "duration_ms",
                                       (double)value->voice.duration_ms) &&
           mano_event_codec_set_text(root, "file", value->voice.file);
}

static bool decode_voice(const mano_json_t *root, mano_recording_event_t *out) {
    static const char *const required[] = {
        "speaker", "scene", "utterance", "start_ms", "duration_ms", "file",
    };

    for (size_t index = 0; index < sizeof(required) / sizeof(required[0]);
         ++index) {
        if (!mano_json_has(root, required[index], strlen(required[index]))) {
            return false;
        }
    }

    char *file = NULL;

    if (mano_json_fields_text_or(root, "file", sizeof("file") - 1U, &file) !=
        MANO_OK) {
        return false;
    }

    mano_recording_event_t result = {0};

    result.voice.speaker =
        mano_json_fields_uint32_or(root, "speaker", sizeof("speaker") - 1U, 0U);

    result.voice.scene =
        mano_event_codec_read_scene(root, &result.voice.has_scene);

    result.voice.utterance = mano_json_fields_uint32_or(
        root, "utterance", sizeof("utterance") - 1U, 0U);

    result.voice.start_ms = mano_json_fields_unsigned_or(
        root, "start_ms", sizeof("start_ms") - 1U, 0U);

    result.voice.duration_ms = mano_json_fields_unsigned_or(
        root, "duration_ms", sizeof("duration_ms") - 1U, 0U);

    result.voice.file = file;
    result.kind = MANO_EVENT_KIND_VOICE;
    mano_recording_event_destroy(out);
    *out = result;
    return true;
}

static bool encode_voice_status(const mano_recording_event_t *value,
                                mano_json_t *root) {
    return mano_event_codec_set_number(root, "speaker",
                                       (double)value->status.speaker) &&
           mano_event_codec_set_number(
               root, "scene",
               (double)(value->status.has_scene
                            ? value->status.scene
                            : MANO_NO_SCENE_JOURNAL_VALUE)) &&
           mano_event_codec_set_number(root, "phase",
                                       (double)value->status.phase);
}

static bool decode_voice_status(const mano_json_t *root,
                                mano_recording_event_t *out) {
    if (!mano_json_has(root, "speaker", sizeof("speaker") - 1U) ||
        !mano_json_has(root, "scene", sizeof("scene") - 1U) ||
        !mano_json_has(root, "phase", sizeof("phase") - 1U)) {
        return false;
    }

    mano_recording_event_t result = {0};

    result.status.speaker =
        mano_json_fields_uint32_or(root, "speaker", sizeof("speaker") - 1U, 0U);

    result.status.scene =
        mano_event_codec_read_scene(root, &result.status.has_scene);

    result.status.phase =
        mano_json_fields_uint32_or(root, "phase", sizeof("phase") - 1U, 0U);

    result.kind = MANO_EVENT_KIND_VOICE_STATUS;
    mano_recording_event_destroy(out);
    *out = result;
    return true;
}

static bool encode_music(const mano_recording_event_t *value,
                         mano_json_t *root) {
    return mano_event_codec_set_number(root, "index",
                                       (double)value->music.index);
}

static bool decode_music(const mano_json_t *root, mano_recording_event_t *out) {
    if (!mano_json_has(root, "index", sizeof("index") - 1U)) {
        return false;
    }

    mano_recording_event_destroy(out);
    memset(out, 0, sizeof(*out));

    out->music.index = mano_json_fields_uint32_or(
        root, "index", sizeof("index") - 1U, MANO_RECORDING_NO_MUSIC_INDEX);

    out->kind = MANO_EVENT_KIND_MUSIC;
    return true;
}

static bool encode_event_body(const mano_recording_event_t *value,
                              mano_json_t *root) {
    switch (value->kind) {
    case MANO_EVENT_KIND_ROOM:
        return mano_event_codec_encode_room(value, root);
    case MANO_EVENT_KIND_CHAT:
        return encode_chat(value, root);
    case MANO_EVENT_KIND_VOICE:
        return encode_voice(value, root);
    case MANO_EVENT_KIND_VOICE_STATUS:
        return encode_voice_status(value, root);
    case MANO_EVENT_KIND_MUSIC:
        return encode_music(value, root);
    case MANO_EVENT_KIND_SCRIPT_STATE:
        return mano_event_codec_encode_script_state(value, root);
    case MANO_EVENT_KIND_SCRIPT_LINE:
        return mano_event_codec_encode_script_line(value, root);
    case MANO_EVENT_KIND_ITEM:
        return mano_event_codec_encode_item(value, root);
    case MANO_EVENT_KIND_UNKNOWN:
    default:
        return true;
    }
}

static bool decode_event_body(const mano_json_t *root, mano_event_kind_t kind,
                              mano_recording_event_t *out) {
    switch (kind) {
    case MANO_EVENT_KIND_ROOM:
        return mano_event_codec_decode_room(root, out);
    case MANO_EVENT_KIND_CHAT:
        return decode_chat(root, out);
    case MANO_EVENT_KIND_VOICE:
        return decode_voice(root, out);
    case MANO_EVENT_KIND_VOICE_STATUS:
        return decode_voice_status(root, out);
    case MANO_EVENT_KIND_MUSIC:
        return decode_music(root, out);
    case MANO_EVENT_KIND_SCRIPT_STATE:
        return mano_event_codec_decode_script_state(root, out);
    case MANO_EVENT_KIND_SCRIPT_LINE:
        return mano_event_codec_decode_script_line(root, out);
    case MANO_EVENT_KIND_ITEM:
        return mano_event_codec_decode_item(root, out);
    case MANO_EVENT_KIND_UNKNOWN:
    default:
        out->kind = MANO_EVENT_KIND_UNKNOWN;
        return true;
    }
}

mano_text_result_t
mano_recording_event_encode(const mano_recording_event_t *value) {
    if (value == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    mano_json_t *root = mano_json_create_object();

    if (root == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    size_t kind_index = (size_t)value->kind;

    if (kind_index >= MANO_EVENT_KIND_COUNT) {
        kind_index = MANO_EVENT_KIND_COUNT - 1U;
    }

    bool ok =
        mano_event_codec_set_number(root, "t", (double)value->time_ms) &&
        mano_event_codec_set_text(root, "k", event_kind_names[kind_index]) &&
        encode_event_body(value, root);

    if (!ok) {
        mano_json_destroy(root);
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    mano_text_result_t dumped = mano_json_dump(root);

    mano_json_destroy(root);

    if (dumped.status != MANO_OK) {
        return dumped;
    }

    size_t length = strlen(dumped.text);
    char *line = realloc(dumped.text, length + 2U);

    if (line == NULL) {
        free(dumped.text);
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    line[length] = '\n';
    line[length + 1U] = '\0';
    return (mano_text_result_t){MANO_OK, line};
}

bool mano_recording_event_decode(const char *line, size_t size,
                                 mano_recording_event_t *out) {
    if (line == NULL || out == NULL) {
        return false;
    }

    mano_json_t *root = NULL;

    if (mano_json_parse(line, size, &root) != MANO_OK ||
        root->kind != MANO_JSON_OBJECT) {
        mano_json_destroy(root);
        return false;
    }

    if (!mano_json_has(root, "t", sizeof("t") - 1U) ||
        !mano_json_has(root, "k", sizeof("k") - 1U)) {
        mano_json_destroy(root);
        return false;
    }

    char *kind = NULL;

    bool ok =
        mano_json_fields_text_or(root, "k", sizeof("k") - 1U, &kind) == MANO_OK;

    if (ok) {
        size_t index = 0U;

        while (index < MANO_EVENT_KIND_COUNT &&
               strcmp(event_kind_names[index], kind) != 0) {
            ++index;
        }

        mano_event_kind_t decoded_kind = index < MANO_EVENT_KIND_COUNT
                                             ? (mano_event_kind_t)index
                                             : MANO_EVENT_KIND_UNKNOWN;

        mano_recording_event_t result = {0};

        result.time_ms =
            mano_json_fields_unsigned_or(root, "t", sizeof("t") - 1U, 0U);

        ok = decode_event_body(root, decoded_kind, &result);

        if (ok) {
            mano_recording_event_destroy(out);
            *out = result;
        } else {
            mano_recording_event_destroy(&result);
        }
    }

    free(kind);
    mano_json_destroy(root);
    return ok;
}
