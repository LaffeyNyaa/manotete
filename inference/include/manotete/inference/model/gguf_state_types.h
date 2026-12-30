#ifndef MANO_INFERENCE_MODEL_GGUF_STATE_TYPES_H
#define MANO_INFERENCE_MODEL_GGUF_STATE_TYPES_H

#include <stddef.h>

#include "manotete/inference/model/gguf_types.h"

/// One metadata key and its parsed value, in file order. The container keeps
/// a flat array of these and looks a key up by scanning it, because the key
/// count of a model file is in the low hundreds.
typedef struct mano_gguf_kv_entry {
    char *key;
    size_t key_size;
    mano_gguf_value_t value;
} mano_gguf_kv_entry_t;

#endif // MANO_INFERENCE_MODEL_GGUF_STATE_TYPES_H
