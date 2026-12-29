#ifndef MANO_INFERENCE_TEXT_BPE_VOCAB_H
#define MANO_INFERENCE_TEXT_BPE_VOCAB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/status.h"
#include "manotete/inference/text/text_window.h"
#include "manotete/inference/text/vocab_state_types.h"

/// The token vocabulary and merge rules of a byte level BPE tokenizer.
typedef struct mano_text_bpe_vocab mano_text_bpe_vocab_t;

/// Builds the vocabulary from `gguf`, which is only borrowed during creation.
/// @return The vocabulary, or NULL on missing or malformed metadata or
/// allocation failure.
mano_text_bpe_vocab_t *mano_text_bpe_vocab_create(const mano_gguf_t *gguf);

/// Releases the vocabulary; NULL is a no-op.
void mano_text_bpe_vocab_destroy(mano_text_bpe_vocab_t *vocab);

/// @return How many tokens the vocabulary holds.
uint32_t mano_text_bpe_vocab_size(const mano_text_bpe_vocab_t *vocab);

/// @param out_size Receives the byte length without the terminator, when
/// non-NULL.
/// @return The borrowed NUL-terminated token text, or NULL when out of range.
const char *mano_text_bpe_vocab_text(const mano_text_bpe_vocab_t *vocab,
                                     uint32_t id, size_t *out_size);

/// @return Whether the token is a control or unknown token.
bool mano_text_bpe_vocab_is_control(const mano_text_bpe_vocab_t *vocab,
                                    uint32_t id);

/// @return How many special tokens the vocabulary declares.
size_t mano_text_bpe_vocab_special_count(const mano_text_bpe_vocab_t *vocab);

/// @return The special token id at `index`, ordered by descending text length.
uint32_t mano_text_bpe_vocab_special_at(const mano_text_bpe_vocab_t *vocab,
                                        size_t index);

/// Encodes one word and appends its token ids to `out`, never clearing it.
/// @param text Full UTF-8 text that `word` points into.
/// @param word Byte offset and length of the word within `text`.
/// @return OK, ERR_INVALID for a window outside `text`, or ERR_ALLOC.
mano_status_t mano_text_bpe_vocab_encode_word(
    const mano_text_bpe_vocab_t *vocab, const char *text, size_t text_size,
    mano_text_window_t word, mano_text_id_list_t *out);

/// Appends the decoded bytes of `id` to `out`.
mano_status_t
mano_text_bpe_vocab_append_piece(const mano_text_bpe_vocab_t *vocab,
                                 uint32_t id, bool special,
                                 mano_text_byte_list_t *out);

#endif // MANO_INFERENCE_TEXT_BPE_VOCAB_H
