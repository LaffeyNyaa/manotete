#ifndef MANO_GAME_TEXT_UTF8_H
#define MANO_GAME_TEXT_UTF8_H

#include <stddef.h>

/// The largest code point boundary at or before `room`, so a byte-budgeted cut
/// never splits a code point and a cut already on a boundary keeps `room`.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param size Byte count of `text`.
/// @param room Byte budget to stay within.
/// @return A byte count no larger than `room` and no larger than `size`.
size_t mano_text_utf8_prefix_length(const char *text, size_t size, size_t room);

#endif // MANO_GAME_TEXT_UTF8_H
