#ifndef MANO_INFERENCE_TEXT_TOKENIZER_H
#define MANO_INFERENCE_TEXT_TOKENIZER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/status.h"

/// A GPT-2 byte level BPE tokenizer bound to one GGUF vocabulary. The handle
/// owns its tables; a caller encodes and decodes through it without keeping any
/// copy of the merge table alive.
typedef struct mano_text_tokenizer mano_text_tokenizer_t;

/// Opens the metadata container at `path` and builds the tokenizer from the
/// vocabulary and merge tables it holds. The path reaches the platform's open
/// call, so it must be NUL-terminated.
/// @return The tokenizer, or NULL when the file cannot be opened, the metadata
/// is missing or malformed, or the tables cannot be allocated.
mano_text_tokenizer_t *mano_text_tokenizer_create(const char *path);

/// Releases the tokenizer and every table it owns; NULL is a no-op.
void mano_text_tokenizer_destroy(mano_text_tokenizer_t *tokenizer);

uint32_t mano_text_tokenizer_vocab_size(const mano_text_tokenizer_t *tokenizer);

/// @return The token id the metadata names as the start of a sequence, or -1
/// when the model declares none.
int64_t mano_text_tokenizer_bos_id(const mano_text_tokenizer_t *tokenizer);

/// @return The token id the metadata names as the end of a sequence, or -1
/// when the model declares none.
int64_t mano_text_tokenizer_eos_id(const mano_text_tokenizer_t *tokenizer);

/// @return Whether the metadata asks for the start token to open a sequence.
bool mano_text_tokenizer_add_bos(const mano_text_tokenizer_t *tokenizer);

/// Encodes UTF-8 text into token ids.
/// @param text Borrowed UTF-8 bytes of `text_size` bytes.
/// @param parse_special Whether special token text is kept as whole special
/// tokens instead of being encoded as ordinary bytes.
/// @param add_special Whether the sequence markers from the metadata wrap the
/// result.
/// @param out_ids Receives a `malloc`ed array of `out_count` ids the caller
/// frees with `free`.
/// @param out_count Receives how many ids were produced.
/// @return OK, ERR_INVALID for a NULL argument, ERR_PARSE when the text ends in
/// a truncated UTF-8 sequence, or ERR_ALLOC.
mano_status_t mano_text_tokenizer_encode(const mano_text_tokenizer_t *tokenizer,
                                         const char *text, size_t text_size,
                                         bool parse_special, bool add_special,
                                         uint32_t **out_ids, size_t *out_count);

/// @param id Token id.
/// @return The borrowed, NUL-terminated text the token stands for, or NULL when
/// `id` is out of range.
const char *
mano_text_tokenizer_token_text(const mano_text_tokenizer_t *tokenizer,
                               uint32_t id);

/// Decodes token ids back into UTF-8 text.
/// @param tokens Borrowed token ids of `token_count` entries.
/// @param special Whether tokens that are not plain text are kept too.
/// @return OK and the `malloc`ed NUL-terminated text the caller frees, or
/// ERR_INVALID for a NULL argument or an out of range id, or ERR_ALLOC.
mano_status_t mano_text_tokenizer_decode(const mano_text_tokenizer_t *tokenizer,
                                         const uint32_t *tokens,
                                         size_t token_count, bool special,
                                         char **out_text);

#endif // MANO_INFERENCE_TEXT_TOKENIZER_H
