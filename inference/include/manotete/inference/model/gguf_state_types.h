#ifndef MANOTETE_INFERENCE_MODEL_GGUF_STATE_TYPES_H
#define MANOTETE_INFERENCE_MODEL_GGUF_STATE_TYPES_H

#include <string>

#include "manotete/inference/model/gguf_types.h"

namespace manotete::inference::model {
/// One metadata key and its parsed value, in file order.
struct kv_entry {
    std::string key;
    gguf_value value;
};
} // namespace manotete::inference::model

#endif // MANOTETE_INFERENCE_MODEL_GGUF_STATE_TYPES_H
