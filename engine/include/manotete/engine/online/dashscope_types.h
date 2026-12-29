#ifndef MANO_ENGINE_ONLINE_DASHSCOPE_TYPES_H
#define MANO_ENGINE_ONLINE_DASHSCOPE_TYPES_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// One enrolled voice known to the voice customization service. The three texts
/// are owned, NUL-terminated and always non-NULL after a successful read;
/// release the entry with
/// `mano_dashscope_voice_entry_destroy`.
typedef struct mano_dashscope_voice_entry {
    char *voice_id;
    char *target_model;
    char *status;
} mano_dashscope_voice_entry_t;

/// A growable run of enrolled voices, filled page by page while listing.
/// `items` is allocated by the callee and released with
/// `mano_dashscope_voice_list_destroy`.
typedef struct mano_dashscope_voice_list {
    mano_dashscope_voice_entry_t *items;
    size_t count;
    size_t capacity;
} mano_dashscope_voice_list_t;

/// One speech synthesis request: whose key, which model and voice, the text,
/// and the two optional overrides. All six are plain text handed in this order,
/// so a swapped pair is a well-formed request that synthesizes the wrong
/// utterance or speaks another character's line. Every text is borrowed for the
/// duration of the call.
typedef struct mano_dashscope_speech {
    const char *api_key;
    size_t api_key_size;
    const char *model;
    size_t model_size;
    const char *text;
    size_t text_size;
    const char *voice;
    size_t voice_size;
    const char *language_hint;
    size_t language_hint_size;
    const char *instruction;
    size_t instruction_size;
} mano_dashscope_speech_t;

/// What an enrollment writes into the voice list: the model the voice will
/// speak with, and the prefix that groups a character's voices. Both texts are
/// borrowed for the call.
typedef struct mano_voice_enrollment {
    const char *target_model;
    size_t target_model_size;
    const char *prefix;
    size_t prefix_size;
} mano_voice_enrollment_t;

/// The stored key paired with the provider it belongs to. Bundling the two is
/// the point: a reversed pair resolves some other vendor's environment variable
/// and hands a live key to the wrong service rather than failing. Both texts
/// are borrowed for the call.
typedef struct mano_api_key_source {
    const char *provider;
    size_t provider_size;
    const char *key;
    size_t key_size;
} mano_api_key_source_t;

/// Result of listing enrolled voices: on OK `voices` holds the owned run, which
/// the caller releases with
/// `mano_dashscope_voice_list_destroy`; it holds no entry
/// when `status` is not OK.
typedef struct mano_dashscope_voice_list_result {
    mano_status_t status;
    mano_dashscope_voice_list_t voices;
} mano_dashscope_voice_list_result_t;

#endif // MANO_ENGINE_ONLINE_DASHSCOPE_TYPES_H
