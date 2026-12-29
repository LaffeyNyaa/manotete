#ifndef MANO_ENGINE_CORE_UTF8_CODEPOINT_TYPES_H
#define MANO_ENGINE_CORE_UTF8_CODEPOINT_TYPES_H

#include <stddef.h>
#include <stdint.h>

/// One code point decoded from UTF-8 plus the number of bytes it consumed.
typedef struct mano_utf8_codepoint {
    uint32_t code;
    size_t length;
} mano_utf8_codepoint_t;

#endif // MANO_ENGINE_CORE_UTF8_CODEPOINT_TYPES_H
