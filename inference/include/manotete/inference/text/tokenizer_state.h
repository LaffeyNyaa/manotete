#ifndef MANO_INFERENCE_TEXT_TOKENIZER_STATE_H
#define MANO_INFERENCE_TEXT_TOKENIZER_STATE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/status.h"

/// Unicode class bits the pretokenizer tests while it splits a word.
#define MANO_TEXT_UNICODE_FLAG_UNDEFINED 0x0001U
#define MANO_TEXT_UNICODE_FLAG_NUMBER 0x0002U
#define MANO_TEXT_UNICODE_FLAG_LETTER 0x0004U
#define MANO_TEXT_UNICODE_FLAG_SEPARATOR 0x0008U
#define MANO_TEXT_UNICODE_FLAG_ACCENT_MARK 0x0010U
#define MANO_TEXT_UNICODE_FLAG_PUNCTUATION 0x0020U
#define MANO_TEXT_UNICODE_FLAG_SYMBOL 0x0040U
#define MANO_TEXT_UNICODE_FLAG_CONTROL 0x0080U
#define MANO_TEXT_UNICODE_FLAG_WHITESPACE 0x0100U

/// The pretokenizer split a model's metadata names.
typedef enum {
    MANO_TEXT_PRE_QWEN2 = 0,
    MANO_TEXT_PRE_HUNYUAN_DENSE = 1
} mano_text_pre_t;

/// @return The class bits of one code point, zero when the tables do not know
/// it.
uint16_t mano_text_unicode_cpt_flags(uint32_t cpt);

/// @return The lower case form of one code point, or the code point itself when
/// it has none.
uint32_t mano_text_unicode_tolower(uint32_t cpt);

/// @return The code point the byte-level BPE alphabet maps one raw byte to.
uint32_t mano_text_unicode_byte_to_cpt(uint8_t byte);

/// Decodes one UTF-8 sequence at `*offset` inside `text`, which is bounded by
/// `text_size`, and advances the offset past it.
/// @param out Receives the code point when this returns OK.
/// @return OK, or ERR_PARSE when the sequence is truncated or malformed,
/// leaving the offset untouched.
mano_status_t mano_text_unicode_cpt_from_utf8(const char *text,
                                              size_t text_size, size_t *offset,
                                              uint32_t *out);

/// Encodes one code point as UTF-8 into `out`, which holds four bytes.
/// @return How many bytes were written.
size_t mano_text_unicode_cpt_to_utf8(uint32_t cpt, char *out);

/// @param out Receives the raw byte the code point stands for.
/// @return OK, or ERR_RANGE when the code point is outside the byte alphabet.
mano_status_t mano_text_unicode_cpt_to_byte(uint32_t cpt, uint8_t *out);

#endif // MANO_INFERENCE_TEXT_TOKENIZER_STATE_H
