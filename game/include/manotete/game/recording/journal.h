#ifndef MANOTETE_GAME_RECORDING_JOURNAL_H
#define MANOTETE_GAME_RECORDING_JOURNAL_H

#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/recording/event.h"

namespace manotete::game::recording {
/// Journal append and replay helpers that read or write recorded event lines.
class journal_io {
  public:
    /// Appends the given encoded event lines to the journal. Called on a worker
    /// thread, so a crash loses at most one flush interval. A failed append
    /// rolls the file back to its previous length so a torn line cannot make
    /// every later append unreadable.
    static bool append_events(const std::string &path,
                              const std::vector<std::string> &lines);

    /// Reads every event of a journal; a torn last line left by a crash is
    /// ignored. `out` is sorted by time already because events are appended in
    /// order.
    static bool read_events(const std::string &path, std::vector<event> &out,
                            std::string &error);
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_JOURNAL_H
