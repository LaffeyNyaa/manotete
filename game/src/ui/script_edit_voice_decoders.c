#include "manotete/game/ui/script_edit_voice_decoders.h"

#include "manotete/engine/core/background_task_set.h"
#include "manotete/game/ui/script_editor_host.h"

mano_background_task_set_t *
mano_script_edit_voice_decoders_of(const mano_script_state_t *state) {
    if (state == NULL) {
        return NULL;
    }

    mano_background_task_set_t **slot = mano_script_state_voice_decoders(state);

    if (*slot == NULL && mano_background_task_set_create(slot) != MANO_OK) {
        return NULL;
    }

    return *slot;
}
