#ifndef MANOTETE_GAME_RECORDING_EVENT_INTERNAL_TYPES_H
#define MANOTETE_GAME_RECORDING_EVENT_INTERNAL_TYPES_H

#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/game/recording/event.h"

namespace manotete::game::recording {
using json = nlohmann::ordered_json;

/// One row of the event table: the kind name written to disk paired with the
/// decoder and encoder of that event kind.
struct event_codec {
    std::string_view name;
    event_kind kind;
    bool (*decode)(const json &root, event &out);
    void (*encode)(const event &value, json &root);
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_EVENT_INTERNAL_TYPES_H
