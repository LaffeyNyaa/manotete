#ifndef MANOTETE_GAME_TEXT_LANGUAGE_H
#define MANOTETE_GAME_TEXT_LANGUAGE_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/core/utf8.h"

namespace manotete::game::text {
/** Local speech synthesis only needs to know whether the text already matches
    the requested voice language, so the first identifying code point decides.
 */
std::string_view guess_language(std::string_view text);
} // namespace manotete::game::text

#endif // MANOTETE_GAME_TEXT_LANGUAGE_H
