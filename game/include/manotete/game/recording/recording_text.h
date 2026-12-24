#ifndef MANOTETE_GAME_RECORDING_RECORDING_TEXT_H
#define MANOTETE_GAME_RECORDING_RECORDING_TEXT_H

#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"

namespace manotete::game::recording {
/// The text of one localization key, copied because a failure or log message
/// outlives the lookup.
/// @throws std::bad_alloc when copying the localized text allocates.
std::string localized(std::string_view key);
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_RECORDING_TEXT_H
