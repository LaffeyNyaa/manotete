#include "manotete/game/assets/online_voice_reporter.h"

#include "manotete/engine/i18n/locale.h"

namespace manotete::game::assets::detail {
void online_voice_reporter::set_error(std::string *error,
                                      std::string_view reason) {
    if (error == nullptr) {
        return;
    }

    *error = engine::i18n::tr(reason);
}
} // namespace manotete::game::assets::detail
