#include <stdbool.h>
#include <stdint.h>

#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/net_util.h"

#define MANO_BOT_CONTEXT_TOKEN_LIMIT 100000U

uint32_t mano_bot_thinking_budget(const char *model, size_t model_size) {
    if (model != NULL &&
        mano_net_text_fold_equal(model, model_size, "qwen4-max", 9U)) {
        return 0U;
    }

    return 32000U;
}

bool mano_bot_media_needs_resolve(const char *path, size_t path_size,
                                  const char *rel, size_t rel_size) {
    return (path == NULL || path_size == 0U) && rel != NULL && rel_size != 0U;
}

bool mano_bot_context_needs_compression(uint32_t prompt_tokens) {
    return prompt_tokens > MANO_BOT_CONTEXT_TOKEN_LIMIT;
}
