#ifndef MANOTETE_GAME_UI_ONLINE_CONFIG_VOICES_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_ONLINE_CONFIG_VOICES_INTERNAL_TYPES_H

#include <cstdint>
#include <string>
#include <string_view>

namespace manotete::game::ui {
/// Parameters of one voice operation; the worker owns its copy so no job object
/// has to outlive it.
struct voice_call {
    std::string api_key;
    std::string voice_id;
    bool delete_operation = false;
    bool delete_all_operation = false;
    std::string_view screen;
    std::uint64_t session = 0;

    /// Set when the worker died before posting its completion, so the dropped
    /// job is at least recorded on the call that outlives it.
    bool dropped = false;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ONLINE_CONFIG_VOICES_INTERNAL_TYPES_H
