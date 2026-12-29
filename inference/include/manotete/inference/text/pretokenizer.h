#ifndef MANO_INFERENCE_TEXT_PRETOKENIZER_H
#define MANO_INFERENCE_TEXT_PRETOKENIZER_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/status.h"
#include "manotete/inference/text/text_window.h"
#include "manotete/inference/text/tokenizer_state.h"

/// Splits one bounded word of `text` into pretokenization windows for `mode`.
/// @param text Full borrowed UTF-8 text; `word` points into its first
/// `text_size` bytes.
/// @param out_spans Receives a `malloc`ed array of `out_count` windows the
/// caller frees with `free`.
/// @return OK, ERR_INVALID for a NULL argument or a window outside `text`, or
/// ERR_ALLOC.
mano_status_t mano_text_pretokenize(mano_text_pre_t mode, const char *text,
                                    size_t text_size, mano_text_window_t word,
                                    mano_text_window_t **out_spans,
                                    size_t *out_count);

#endif // MANO_INFERENCE_TEXT_PRETOKENIZER_H
