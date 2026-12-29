#ifndef MANO_INFERENCE_TEXT_UNICODE_DATA_H
#define MANO_INFERENCE_TEXT_UNICODE_DATA_H

#include <stddef.h>
#include <stdint.h>

/// @return The class bits of one code point, zero when the tables do not know
/// it.
uint16_t mano_text_unicode_cpt_flags(uint32_t cpt);

/// @return The lower case form of one code point, or the code point itself when
/// it has none.
uint32_t mano_text_unicode_tolower(uint32_t cpt);

#endif // MANO_INFERENCE_TEXT_UNICODE_DATA_H
