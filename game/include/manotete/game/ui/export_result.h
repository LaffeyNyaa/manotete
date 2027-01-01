#ifndef MANO_GAME_UI_EXPORT_RESULT_H
#define MANO_GAME_UI_EXPORT_RESULT_H

#include "manotete/game/ui/screen_host.h"

typedef struct mano_game mano_game_t;

/// Reports a finished video export job: a successful export updates the
/// editor's message modal, while a failed one logs the cause and shows the
/// shared error dialog. Does nothing while no export job is running.
void mano_export_result_report(const mano_game_t *game);

/// Screen-host entry point for reporting a finished video export job.
void mano_screen_host_report_result(const mano_screen_host_t *host);

#endif // MANO_GAME_UI_EXPORT_RESULT_H
