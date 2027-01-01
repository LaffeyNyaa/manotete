#ifndef MANO_GAME_UI_ERROR_REPORT_H
#define MANO_GAME_UI_ERROR_REPORT_H

#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/ui/screen_host.h"

typedef struct mano_game mano_game_t;

/// Substitutes `path` for the `{}` placeholder in `text`, or copies `text`
/// unchanged when it has no placeholder. A template without a usable
/// placeholder still shows its own text.
/// @return OK and the owned NUL-terminated message, which the caller frees.
mano_text_result_t mano_error_report_format_path(const char *text,
                                                 size_t text_size,
                                                 const char *path,
                                                 size_t path_size);

/// @return The borrowed localization key describing `operation`.
const char *
mano_error_report_failure_message_key(mano_file_operation_t operation);

/// Shows the shared error dialog under the admission rules: a visible dialog
/// keeps its text, one fading out queues the message, and anything beyond the
/// capacity is dropped.
void mano_error_report_show(const mano_game_t *game, const char *title,
                            size_t title_size, const char *message,
                            size_t message_size);

/// Drains the engine's asynchronous file-failure queue into the error dialog.
void mano_error_report_pump_file_failures(const mano_game_t *game);

/// Pumps asynchronous file-operation failures into the screen host's error
/// dialog.
void mano_screen_host_pump_file_failures(const mano_screen_host_t *host);

#endif // MANO_GAME_UI_ERROR_REPORT_H
