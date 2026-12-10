#pragma once

#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"

namespace manotete::game::recording {

/** The text of one localization key, copied because a failure or log message
    outlives the lookup. */
std::string localized(std::string_view key);

} // namespace manotete::game::recording
