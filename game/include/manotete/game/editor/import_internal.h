#ifndef MANOTETE_GAME_EDITOR_IMPORT_INTERNAL_H
#define MANOTETE_GAME_EDITOR_IMPORT_INTERNAL_H

#include <string>

#include "manotete/game/editor/editor.h"

/** The conversion half of the editor's imports. It runs on a worker thread, so
    it takes everything from the job snapshot and never reads editor state. */
namespace manotete::game::editor {
/** Short random id used as the stored stem of an imported music file. */
std::string random_music_id();

/** Carries out the conversion the job asked for and records its outcome in the
    job, which the main thread collects once `finished` is set. */
void run_import_job(import_job &job);
} // namespace manotete::game::editor

#endif // MANOTETE_GAME_EDITOR_IMPORT_INTERNAL_H
