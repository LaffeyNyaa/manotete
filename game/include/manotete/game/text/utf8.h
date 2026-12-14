#ifndef MANOTETE_GAME_TEXT_UTF8_H
#define MANOTETE_GAME_TEXT_UTF8_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/core/utf8.h"

namespace manotete::game::text {
/** The largest code point boundary at or before `room`, so a byte-budgeted cut
    never splits a code point and a cut already on a boundary keeps `room`. */
std::size_t utf8_prefix_length(std::string_view text, std::size_t room);
} // namespace manotete::game::text

#endif // MANOTETE_GAME_TEXT_UTF8_H
