#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_INTERNAL_TYPES_H

#include <atomic>
#include <string>

#include "manotete/engine/media/audio.h"

namespace manotete::game::ui::script_edit {
/// One in-flight decode shared with its worker; `done` publishes the result.
/// The path travels inside the job so the worker closure captures only the
/// shared pointer, which the task pool can copy without a throwing move.
struct preview_voice_job {
    std::string path;
    engine::media::clip clip;
    bool ok = false;
    std::atomic<bool> done{false};
};
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_INTERNAL_TYPES_H
