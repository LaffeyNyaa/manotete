#ifndef MANO_INFERENCE_TEXT_VOCAB_STATE_H
#define MANO_INFERENCE_TEXT_VOCAB_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/status.h"
#include "manotete/inference/text/vocab_state_types.h"

/// FNV-1a 64-bit over a raw byte block: the tables hash token bytes with
/// embedded separators, not C strings, so the length travels with the pointer.
uint64_t mano_text_vocab_hash_bytes(const char *bytes, size_t size);

/// Vocabulary and merge tables owned by one BPE tokenizer. The GGUF container
/// is only borrowed during creation, so the state outlives it.
typedef struct mano_text_vocab_state mano_text_vocab_state_t;

/// Builds the tables from the GGUF tokenizer metadata.
/// @return The state, or NULL when a table is missing, short, oversized or
/// cannot be allocated.
mano_text_vocab_state_t *mano_text_vocab_state_create(const mano_gguf_t *gguf);

/// Releases the state and everything it owns; NULL is a no-op.
void mano_text_vocab_state_destroy(mano_text_vocab_state_t *state);

/// @return How many tokens the vocabulary holds.
uint32_t mano_text_vocab_state_size(const mano_text_vocab_state_t *state);

/// @param out_size Receives the byte length without the terminator, when
/// non-NULL.
/// @return The borrowed NUL-terminated token text, or NULL when `id` is out of
/// range.
const char *mano_text_vocab_state_text(const mano_text_vocab_state_t *state,
                                       uint32_t id, size_t *out_size);

/// @return Whether the token is a control or unknown token.
bool mano_text_vocab_state_is_control(const mano_text_vocab_state_t *state,
                                      uint32_t id);

/// @return How many special tokens the vocabulary declares.
size_t
mano_text_vocab_state_special_count(const mano_text_vocab_state_t *state);

/// @return The special token id at `index`, ordered by descending text length.
uint32_t mano_text_vocab_state_special_at(const mano_text_vocab_state_t *state,
                                          size_t index);

/// Appends the decoded bytes of `id` to `out`, skipping control and unknown
/// tokens unless `special` is set.
mano_status_t
mano_text_vocab_state_append_piece(const mano_text_vocab_state_t *state,
                                   uint32_t id, bool special,
                                   mano_text_byte_list_t *out);

/// Table lookups used by the BPE word encoder in this layer.
/// @return Whether `left` and `right` form a merge rule; `out_rank` receives
/// its rank when found.
bool mano_text_vocab_find_merge(const mano_text_vocab_state_t *state,
                                const char *left, size_t left_size,
                                const char *right, size_t right_size,
                                int32_t *out_rank);

/// @return Whether a token holds exactly `bytes`; `out_id` receives its id.
bool mano_text_vocab_find_token(const mano_text_vocab_state_t *state,
                                const char *bytes, size_t size,
                                uint32_t *out_id);

/// Appends one id to a plain growable id list.
mano_status_t mano_text_id_list_push(mano_text_id_list_t *list, uint32_t id);

/// Ensures room for at least `capacity` ids.
mano_status_t mano_text_id_list_reserve(mano_text_id_list_t *list,
                                        size_t capacity);

/// Appends one raw byte to a plain growable byte list.
mano_status_t mano_text_byte_list_push(mano_text_byte_list_t *list, char byte);

/// Appends the NUL terminator after the bytes already pushed, leaving `count`
/// as the byte length.
mano_status_t mano_text_byte_list_terminate(mano_text_byte_list_t *list);

#endif // MANO_INFERENCE_TEXT_VOCAB_STATE_H
