#ifndef MANO_GAME_UI_BOTS_STATS_CAPTION_H
#define MANO_GAME_UI_BOTS_STATS_CAPTION_H

#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"

/// Composes the footer line reporting a bot's context size and cached share.
/// The text is formatted in the active language; the caller frees it.
/// @param context_tokens Context size reported by the bot footer.
/// @param cache_permille Cached share of that context, in permille.
mano_text_result_t mano_bots_stats_caption_text(uint32_t context_tokens,
                                                uint32_t cache_permille);

#endif // MANO_GAME_UI_BOTS_STATS_CAPTION_H
