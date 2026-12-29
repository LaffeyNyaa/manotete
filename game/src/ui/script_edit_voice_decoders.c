#include "manotete/game/ui/script_edit_voice_decoders.h"

#include "manotete/engine/core/background_task_set.h"
#include "manotete/game/ui/script_editor_host.h"

mano_background_task_set_t *
mano_script_edit_voice_decoders_of(mano_script_state_t *state) {
    return *mano_script_state_voice_decoders(state);
}
