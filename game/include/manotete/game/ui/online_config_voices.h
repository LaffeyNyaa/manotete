#ifndef MANOTETE_GAME_UI_ONLINE_CONFIG_VOICES_H
#define MANOTETE_GAME_UI_ONLINE_CONFIG_VOICES_H

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/ui/online_config_fields.h"

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui::online_config_fields::voices_detail {
/// Result of one finished voice operation, handed back to the opening of the
/// screen that queued it.
struct voice_completion {
    std::string_view screen;
    std::uint64_t session = 0;
    bool delete_operation = false;
    bool ok = false;
    std::vector<std::string> voice_ids;
};

/// Queues the account's cloned voice list; the caller has already resolved a
/// non-empty key.
void queue_list(core::state &game, voices value);

/// Queues the deletion of one cloned voice of the account.
void queue_delete(core::state &game, voices value, const std::string &voice_id);

/// Queues deleting every cloned voice of the account.
void queue_delete_all(core::state &game, voices value);

/// Reports a failed voice operation through the shared error dialog.
void show_error(core::state &game, std::string_view key);

/// Collects the finished operations queued by `screen`.
std::vector<voice_completion> take_completions(std::string_view screen);
} // namespace manotete::game::ui::online_config_fields::voices_detail

#endif // MANOTETE_GAME_UI_ONLINE_CONFIG_VOICES_H
