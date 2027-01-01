#ifndef MANO_GAME_RECORDING_EVENT_CODEC_H
#define MANO_GAME_RECORDING_EVENT_CODEC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/json.h"
#include "manotete/game/recording/event_types.h"

/// Shared JSON field helpers for the recording journal codecs.

void mano_event_codec_set_wire_text(char *out, size_t capacity,
                                    const char *text, size_t size);

void mano_event_codec_set_wire_cstr(char *out, size_t capacity,
                                    const char *text);

void mano_event_codec_set_wire_cstr(char *out, size_t capacity,
                                    const char *text);

bool mano_event_codec_set_number(const mano_json_t *root, const char *key,
                                 double value);

bool mano_event_codec_set_bool(const mano_json_t *root, const char *key,
                               bool value);

bool mano_event_codec_set_text(const mano_json_t *root, const char *key,
                               const char *text);

bool mano_event_codec_set_byte_array(const mano_json_t *root, const char *key,
                                     const uint8_t *values, size_t count);

void mano_event_codec_read_byte_array(const mano_json_t *root, const char *key,
                                      uint8_t *out, size_t count);

int32_t mano_event_codec_read_scene(const mano_json_t *root, bool *has_scene);

/// Encodes the room event body; owns no root.
bool mano_event_codec_encode_room(const mano_recording_event_t *value,
                                  const mano_json_t *root);

/// Decodes the room event body; owns no root.
bool mano_event_codec_decode_room(const mano_json_t *root,
                                  mano_recording_event_t *out);

/// Encodes the script state, script line and item event bodies.
bool mano_event_codec_encode_script_state(const mano_recording_event_t *value,
                                          const mano_json_t *root);

bool mano_event_codec_decode_script_state(const mano_json_t *root,
                                          mano_recording_event_t *out);

bool mano_event_codec_encode_script_line(const mano_recording_event_t *value,
                                         const mano_json_t *root);

bool mano_event_codec_decode_script_line(const mano_json_t *root,
                                         mano_recording_event_t *out);

bool mano_event_codec_encode_item(const mano_recording_event_t *value,
                                  const mano_json_t *root);

bool mano_event_codec_decode_item(const mano_json_t *root,
                                  mano_recording_event_t *out);

#endif // MANO_GAME_RECORDING_EVENT_CODEC_H
