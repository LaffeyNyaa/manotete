#pragma once

#include <string>
#include <string_view>

#include "mano/engine/i18n/locale.h"

namespace mano::game::recording {

/** The text of one localization key, copied because a failure or log message
    outlives the lookup. */
inline std::string localized(std::string_view key) {
    return std::string(engine::i18n::tr(key));
}

} // namespace mano::game::recording
