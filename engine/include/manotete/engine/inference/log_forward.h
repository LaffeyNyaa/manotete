#ifndef MANO_ENGINE_INFERENCE_LOG_FORWARD_H
#define MANO_ENGINE_INFERENCE_LOG_FORWARD_H

#include "manotete/engine/inference/module_abi_types.h"

/// The catalog key of the sentence a stage prints; the sentence states which
/// numeric fields it consumes.
/// @param stage Stage reported by the module.
/// @return The NUL-terminated key, or NULL for a stage this engine does not
/// know.
const char *mano_log_stage_key(mano_log_stage_t stage);

#endif // MANO_ENGINE_INFERENCE_LOG_FORWARD_H
