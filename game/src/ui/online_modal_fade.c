#include "manotete/game/ui/online_modal_fade.h"

#include <stdlib.h>

#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/fade.h"

void mano_online_modal_fade_advance_config(mano_online_config_modal_t *modal,
                                           float delta) {
    mano_fade_sync(&modal->fade, modal->open && !modal->closing);
    mano_fade_advance(&modal->fade, delta);
}

void mano_online_modal_fade_advance_voices(mano_online_voices_modal_t *modal,
                                           float delta) {
    mano_fade_sync(&modal->fade, modal->open && !modal->closing);
    mano_fade_advance(&modal->fade, delta);
    mano_fade_sync(&modal->confirm_fade, modal->confirm_open);
    mano_fade_advance(&modal->confirm_fade, delta);
}

void mano_online_modal_fade_release_config(mano_online_config_modal_t *modal) {
    modal->open = false;
    modal->closing = false;
    mano_fade_reset(&modal->fade);
    modal->provider = (mano_dropdown_state_t){0};
    modal->model = (mano_dropdown_state_t){0};
    modal->focus_request = false;
}

void mano_online_modal_fade_cancel_jobs(mano_online_voices_modal_t *modal) {
    for (size_t index = 0U; index < modal->jobs.count; ++index) {
        modal->jobs.items[index].wanted = false;
    }
}

void mano_online_modal_fade_release_voices(mano_online_voices_modal_t *modal) {
    mano_online_modal_fade_cancel_jobs(modal);

    modal->open = false;
    modal->closing = false;
    mano_fade_reset(&modal->fade);
    modal->confirm_open = false;
    mano_fade_reset(&modal->confirm_fade);
    free(modal->api_key);
    modal->api_key = NULL;
    mano_text_list_destroy(&modal->ids);

    for (size_t index = 0U; index < modal->jobs.count; ++index) {
        free(modal->jobs.items[index].api_key);
        free(modal->jobs.items[index].voice_id);
    }

    free(modal->jobs.items);
    modal->jobs.items = NULL;
    modal->jobs.count = 0U;
    modal->jobs.capacity = 0U;
    modal->session = 0U;
}
