#ifndef MANO_INFERENCE_TEXT_VOCAB_STATE_TYPES_H
#define MANO_INFERENCE_TEXT_VOCAB_STATE_TYPES_H

#include <stddef.h>
#include <stdint.h>

/// Token attribute bits mapped from GGUF `tokenizer.ggml.token_type`.
#define MANO_TEXT_TOKEN_ATTR_NORMAL 0x0001U
#define MANO_TEXT_TOKEN_ATTR_UNKNOWN 0x0002U
#define MANO_TEXT_TOKEN_ATTR_CONTROL 0x0004U
#define MANO_TEXT_TOKEN_ATTR_USER_DEFINED 0x0008U
#define MANO_TEXT_TOKEN_ATTR_UNUSED 0x0010U
#define MANO_TEXT_TOKEN_ATTR_BYTE 0x0020U
#define MANO_TEXT_TOKEN_ATTR_UNDEFINED 0x0040U

/// Sentinel for an empty open-addressing slot.
#define MANO_TEXT_TOKEN_ID_INVALID 0xFFFFFFFFU

/// One vocabulary row: the owned NUL-terminated token text, its byte length,
/// score and attribute bits.
typedef struct mano_text_token_data {
    char *text;
    size_t text_size;
    float score;
    uint32_t attr;
} mano_text_token_data_t;

/// One open-addressing slot in the token text hash table.
typedef struct mano_text_vocab_entry {
    uint64_t hash;
    uint32_t id;
} mano_text_vocab_entry_t;

/// One merge rule slot: FNV-1a hash of both sides plus a NUL, the offset of
/// the rule in the merge arena, and its rank.
typedef struct mano_text_merge_entry {
    uint64_t hash;
    uint32_t text_offset;
    int32_t rank;
} mano_text_merge_entry_t;

/// A growable list of token ids, shared by the BPE encoder and tokenizer.
typedef struct mano_text_id_list {
    uint32_t *items;
    size_t count;
    size_t capacity;
} mano_text_id_list_t;

/// A growable list of raw bytes, used while decoding token pieces.
typedef struct mano_text_byte_list {
    char *items;
    size_t count;
    size_t capacity;
} mano_text_byte_list_t;

/// The owned vocabulary and merge tables behind one BPE tokenizer. Shared
/// within the text layer so the loader and piece decoder can split by
/// responsibility; external callers only ever hold the opaque typedef.
struct mano_text_vocab_state {
    uint32_t vocab_size;
    mano_text_token_data_t *tokens;
    mano_text_vocab_entry_t *vocab_table;
    size_t table_capacity;
    char *merge_arena;
    size_t merge_arena_size;
    size_t merge_arena_capacity;
    mano_text_merge_entry_t *merge_table;
    size_t merge_table_capacity;
    uint32_t *special_ids;
    size_t special_count;
};

#endif // MANO_INFERENCE_TEXT_VOCAB_STATE_TYPES_H
