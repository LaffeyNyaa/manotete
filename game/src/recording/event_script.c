#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/event_codec.h"

bool mano_event_codec_encode_script_state(const mano_recording_event_t *value,
                                          const mano_json_t *root) {
    return mano_event_codec_set_bool(root, "active",
                                     value->script_state.active) &&
           mano_event_codec_set_text(root, "name", value->script_state.name) &&
           mano_event_codec_set_number(root, "total_lines",
                                       (double)value->script_state.total_lines);
}

bool mano_event_codec_decode_script_state(const mano_json_t *root,
                                          mano_recording_event_t *out) {
    if (!mano_json_has(root, "active", sizeof("active") - 1U) ||
        !mano_json_has(root, "name", sizeof("name") - 1U) ||
        !mano_json_has(root, "total_lines", sizeof("total_lines") - 1U)) {
        return false;
    }

    char *name = NULL;

    if (mano_json_fields_text_or(root, "name", sizeof("name") - 1U, &name) !=
        MANO_OK) {
        return false;
    }

    mano_recording_event_t result = {0};

    result.script_state.active = mano_json_fields_boolean_or(
        root, "active", sizeof("active") - 1U, false);

    result.script_state.name = name;

    result.script_state.total_lines = mano_json_fields_uint32_or(
        root, "total_lines", sizeof("total_lines") - 1U, 0U);

    result.kind = MANO_EVENT_KIND_SCRIPT_STATE;
    mano_recording_event_destroy(out);
    *out = result;
    return true;
}

bool mano_event_codec_encode_script_line(const mano_recording_event_t *value,
                                         const mano_json_t *root) {
    const mano_recording_script_line_event_t *line = &value->script_line;
    mano_json_t *actors = mano_json_create_array();

    if (actors == NULL) {
        return false;
    }

    bool ok =
        mano_event_codec_set_number(root, "line", (double)line->line) &&
        mano_event_codec_set_number(root, "total_lines",
                                    (double)line->total_lines) &&
        mano_event_codec_set_number(root, "utterance",
                                    (double)line->utterance) &&
        mano_event_codec_set_bool(root, "voiced", line->voiced) &&
        mano_event_codec_set_bool(root, "preset_voiced", line->preset_voiced) &&
        mano_event_codec_set_bool(root, "echo", line->echo) &&
        mano_event_codec_set_text(root, "background", line->background) &&
        mano_event_codec_set_text(root, "name", line->name) &&
        mano_event_codec_set_text(root, "text", line->text) &&
        mano_event_codec_set_byte_array(root, "color", line->color, 3U);

    for (size_t index = 0; ok && index < line->actors.count; ++index) {
        const mano_recording_script_actor_event_t *actor =
            &line->actors.items[index];

        mano_json_t *node = mano_json_create_object();

        ok = node != NULL &&
             mano_event_codec_set_text(node, "sprite", actor->sprite) &&
             mano_event_codec_set_number(node, "position",
                                         (double)actor->position) &&
             mano_event_codec_set_bool(node, "humanoid", actor->humanoid) &&
             mano_json_array_push(actors, node) == MANO_OK;

        if (node != NULL && !ok) {
            mano_json_destroy(node);
        }
    }

    ok = ok && mano_json_set(root, "actors", sizeof("actors") - 1U, actors) ==
                   MANO_OK;

    if (!ok) {
        mano_json_destroy(actors);
    }

    return ok;
}

static bool actor_from_json(const mano_json_t *value,
                            mano_recording_script_actor_event_t *out) {
    if (value == NULL || value->kind != MANO_JSON_OBJECT ||
        !mano_json_has(value, "sprite", sizeof("sprite") - 1U) ||
        !mano_json_has(value, "position", sizeof("position") - 1U)) {
        return false;
    }

    char *sprite = NULL;

    if (mano_json_fields_text_or(value, "sprite", sizeof("sprite") - 1U,
                                 &sprite) != MANO_OK) {
        return false;
    }

    out->sprite = sprite;

    out->position = mano_json_fields_uint32_or(value, "position",
                                               sizeof("position") - 1U, 1U);

    out->humanoid = mano_json_fields_boolean_or(value, "humanoid",
                                                sizeof("humanoid") - 1U, true);

    return true;
}

bool mano_event_codec_decode_script_line(const mano_json_t *root,
                                         mano_recording_event_t *out) {
    static const char *const required[] = {
        "line", "total_lines", "utterance", "background", "name", "text",
    };

    for (size_t index = 0; index < sizeof(required) / sizeof(required[0]);
         ++index) {
        if (!mano_json_has(root, required[index], strlen(required[index]))) {
            return false;
        }
    }

    char *texts[3] = {NULL, NULL, NULL};
    const char *fields[3] = {"background", "name", "text"};

    for (size_t index = 0; index < 3U; ++index) {
        if (mano_json_fields_text_or(root, fields[index], strlen(fields[index]),
                                     &texts[index]) != MANO_OK) {
            free(texts[0]);
            free(texts[1]);
            free(texts[2]);
            return false;
        }
    }

    mano_recording_event_t result = {0};
    result.script_line.background = texts[0];
    result.script_line.name = texts[1];
    result.script_line.text = texts[2];

    result.script_line.line =
        mano_json_fields_uint32_or(root, "line", sizeof("line") - 1U, 0U);

    result.script_line.total_lines = mano_json_fields_uint32_or(
        root, "total_lines", sizeof("total_lines") - 1U, 0U);

    result.script_line.utterance = mano_json_fields_uint32_or(
        root, "utterance", sizeof("utterance") - 1U, 0U);

    result.script_line.voiced = mano_json_fields_boolean_or(
        root, "voiced", sizeof("voiced") - 1U, false);

    result.script_line.preset_voiced = mano_json_fields_boolean_or(
        root, "preset_voiced", sizeof("preset_voiced") - 1U, false);

    result.script_line.echo =
        mano_json_fields_boolean_or(root, "echo", sizeof("echo") - 1U, false);

    mano_event_codec_read_byte_array(root, "color", result.script_line.color,
                                     3U);

    const mano_json_t *actors =
        mano_json_get(root, "actors", sizeof("actors") - 1U);

    if (actors != NULL && actors->kind == MANO_JSON_ARRAY) {
        size_t index = 0U;

        for (const mano_json_t *item = actors->child;
             item != NULL && index < MANO_RECORDING_MAX_SCRIPT_ACTORS;
             item = item->next, ++index) {
            if (!actor_from_json(
                    item, &result.script_line.actors
                               .items[result.script_line.actors.count])) {
                goto fail;
            }

            ++result.script_line.actors.count;
        }

        result.script_line.actors.capacity = result.script_line.actors.count;
    }

    result.kind = MANO_EVENT_KIND_SCRIPT_LINE;
    mano_recording_event_destroy(out);
    *out = result;
    return true;

fail:
    mano_recording_event_destroy(&result);

    return false;
}

bool mano_event_codec_encode_item(const mano_recording_event_t *value,
                                  const mano_json_t *root) {
    const mano_recording_item_event_t *item = &value->item;

    bool ok =
        mano_event_codec_set_number(root, "actor", (double)item->actor) &&
        mano_event_codec_set_number(root, "item", (double)item->item) &&
        mano_event_codec_set_number(root, "target", (double)item->target) &&
        mano_event_codec_set_number(root, "scene", (double)item->scene) &&
        mano_event_codec_set_number(root, "image_size",
                                    (double)item->image_size) &&
        mano_event_codec_set_number(root, "kind", (double)item->kind) &&
        mano_event_codec_set_number(root, "view", (double)item->view) &&
        mano_event_codec_set_bool(root, "found", item->found != 0U) &&
        mano_event_codec_set_bool(root, "has_image", item->has_image != 0U) &&
        mano_event_codec_set_text(root, "item_name", item->item_name) &&
        mano_event_codec_set_text(root, "item_description",
                                  item->item_description) &&
        mano_event_codec_set_text(root, "actor_name", item->actor_name) &&
        mano_event_codec_set_text(root, "actor_nickname",
                                  item->actor_nickname) &&
        mano_event_codec_set_text(root, "target_name", item->target_name);

    if (ok && item->has_image != 0U) {
        ok = mano_event_codec_set_byte_array(
            root, "image_hash", item->image_hash, MANO_RECORDING_HASH_SIZE);
    }

    return ok;
}

bool mano_event_codec_decode_item(const mano_json_t *root,
                                  mano_recording_event_t *out) {
    static const char *const required[] = {
        "actor",
        "item",
        "target",
        "scene",
        "image_size",
        "kind",
        "view",
        "found",
        "has_image",
        "item_name",
        "item_description",
        "actor_name",
        "target_name",
    };

    for (size_t index = 0; index < sizeof(required) / sizeof(required[0]);
         ++index) {
        if (!mano_json_has(root, required[index], strlen(required[index]))) {
            return false;
        }
    }

    mano_recording_event_t result = {0};
    mano_recording_item_event_t *item = &result.item;

    item->actor =
        mano_json_fields_uint32_or(root, "actor", sizeof("actor") - 1U, 0U);

    item->item =
        mano_json_fields_uint32_or(root, "item", sizeof("item") - 1U, 0U);

    item->target =
        mano_json_fields_uint32_or(root, "target", sizeof("target") - 1U, 0U);

    item->scene =
        mano_json_fields_int32_or(root, "scene", sizeof("scene") - 1U, 0);

    item->image_size = mano_json_fields_uint32_or(
        root, "image_size", sizeof("image_size") - 1U, 0U);

    item->kind =
        mano_json_fields_byte_or(root, "kind", sizeof("kind") - 1U, 0U);

    item->view =
        mano_json_fields_byte_or(root, "view", sizeof("view") - 1U, 0U);

    item->found =
        mano_json_fields_boolean_or(root, "found", sizeof("found") - 1U, false)
            ? 1U
            : 0U;

    item->has_image = mano_json_fields_boolean_or(
                          root, "has_image", sizeof("has_image") - 1U, false)
                          ? 1U
                          : 0U;

    char *text = NULL;

    const char *fields[5] = {"item_name", "item_description", "actor_name",
                             "target_name", "actor_nickname"};

    char *targets[5] = {item->item_name, item->item_description,
                        item->actor_name, item->target_name,
                        item->actor_nickname};

    size_t capacities[5] = {sizeof(item->item_name),
                            sizeof(item->item_description),
                            sizeof(item->actor_name), sizeof(item->target_name),
                            sizeof(item->actor_nickname)};

    for (size_t index = 0; index < 5U; ++index) {
        if (mano_json_fields_text_or(root, fields[index], strlen(fields[index]),
                                     &text) != MANO_OK) {
            return false;
        }

        mano_event_codec_set_wire_cstr(targets[index], capacities[index], text);
        free(text);
        text = NULL;
    }

    mano_event_codec_read_byte_array(root, "image_hash", item->image_hash,
                                     MANO_RECORDING_HASH_SIZE);

    result.kind = MANO_EVENT_KIND_ITEM;
    *out = result;
    return true;
}
