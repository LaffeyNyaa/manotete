#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "mano/game/recording/event.h"

namespace mano::game::recording {

/** Appends the given encoded event lines to the journal. Called on a worker
    thread, so a crash loses at most one flush interval. */
bool append_events(const std::string &path,
                   const std::vector<std::string> &lines);

/** Reads every event of a journal; a torn last line left by a crash is
    ignored. `out` is sorted by time already because events are appended in
    order. */
bool read_events(const std::string &path, std::vector<event> &out,
                 std::string &error);

} // namespace mano::game::recording
