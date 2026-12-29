#ifndef MANO_GAME_RECORDING_JOURNAL_H
#define MANO_GAME_RECORDING_JOURNAL_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/recording/event.h"
#include "manotete/game/recording/recording_text_types.h"

/// Appends encoded event lines to the journal; called on a worker thread so a
/// crash loses at most one flush interval. A failed append rolls the file back
/// to its previous length so a torn line cannot make every later append
/// unreadable.
bool mano_journal_append_events(const char *path, size_t path_size,
                                const mano_recording_text_list_t *lines);

/// Reads every event of a journal; a torn last line left by a crash is ignored.
/// @param out Replaced with the decoded events, in append order.
/// @param error Optional owned localized error text on failure; caller frees.
bool mano_journal_read_events(const char *path, size_t path_size,
                              mano_recording_event_list_t *out, char **error);

#endif // MANO_GAME_RECORDING_JOURNAL_H
