#ifndef MANOTETE_GAME_UI_ONLINE_CONFIG_VOICES_H
#define MANOTETE_GAME_UI_ONLINE_CONFIG_VOICES_H

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/ui/online_config_fields.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::online_config_fields {
/// Result of one finished voice operation, handed back to the opening of the
/// screen that queued it.
struct voice_completion {
    std::string_view screen;
    std::uint64_t session = 0;
    bool delete_operation = false;
    bool ok = false;
    std::vector<std::string> voice_ids;
};
} // namespace manotete::game::ui::online_config_fields

#endif // MANOTETE_GAME_UI_ONLINE_CONFIG_VOICES_H
