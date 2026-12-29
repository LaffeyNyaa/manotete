#ifndef MANO_ENGINE_ONLINE_DASHSCOPE_JSON_READER_H
#define MANO_ENGINE_ONLINE_DASHSCOPE_JSON_READER_H

#include <stdbool.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/online/dashscope_types.h"

/// Reads enrolled-voice entries out of DashScope customization responses.
/// `item` is a borrowed parsed JSON node; the call never modifies it.
/// @param item Borrowed parsed JSON item; a non-object yields an entry whose
/// three texts are all empty.
/// @param out Receives the entry, replacing its contents; every recognized
/// text field (`voice_id`, `target_model`, `status`) is copied into an owned
/// block, empty when absent or not a string.
/// @return OK, ERR_INVALID for a NULL `out`, or ERR_ALLOC.
mano_status_t
mano_dashscope_json_reader_voice_entry_of(const mano_json_t *item,
                                          mano_dashscope_voice_entry_t *out);

/// Reports whether a parsed DashScope response carries the service's failure
/// envelope, which every DashScope service shares: a top-level `code` member,
/// or an `output` object whose `success` is false or that carries an `error`
/// member.
/// @param body Borrowed parsed response; may be NULL.
/// @return True for the failure envelope; false for a NULL or non-object body
/// and for a successful response.
bool mano_dashscope_json_reader_failed(const mano_json_t *body);

#endif // MANO_ENGINE_ONLINE_DASHSCOPE_JSON_READER_H
