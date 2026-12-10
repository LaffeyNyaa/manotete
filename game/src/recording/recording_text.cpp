#include "manotete/game/recording/recording_text.h"

#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"

namespace manotete::game::recording {

std::string localized(std::string_view key) {
    return std::string(engine::i18n::tr(key));
}

} // namespace manotete::game::recording
