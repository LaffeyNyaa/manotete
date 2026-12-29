#include "manotete/game/ui/bots_stats_caption.h"

#include <stdio.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"

static void format_token_text(uint32_t tokens, char *out, size_t capacity) {
    if (tokens < 1000U) {
        snprintf(out, capacity, "%u", (unsigned)tokens);
        return;
    }

    // Tenths of a K, rounded half up in integers, so the readout never
    // depends on the floating-point formatting locale.
    const uint32_t tenths = (tokens + 50U) / 100U;

    if (tenths % 10U == 0U) {
        snprintf(out, capacity, "%uK", (unsigned)(tenths / 10U));
    } else {
        snprintf(out, capacity, "%u.%uK", (unsigned)(tenths / 10U),
                 (unsigned)(tenths % 10U));
    }
}

mano_text_result_t mano_bots_stats_caption_text(uint32_t context_tokens,
                                                uint32_t cache_permille) {
    char tokens[32];
    char permille[32];

    format_token_text(context_tokens, tokens, sizeof(tokens));

    snprintf(permille, sizeof(permille), "%u",
             (unsigned)(cache_permille / 10U));

    return mano_locale_format(mano_locale_instance(), "botsStats", tokens,
                              permille);
}
