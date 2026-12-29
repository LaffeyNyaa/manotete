#include "manotete/game/ui/online_modal_fade.h"

#include <stdlib.h>

#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/fade.h"

static void approach(float *value, float target, float delta) {
    const float step = MANO_ONLINE_MODAL_FADE_SPEED * delta;

    if (*value < target) {
        *value = *value + step < target ? *value + step : target;
    } else if (*value > target) {
        *value = *value - step > target ? *value - step : target;
    }
}

void mano_online_modal_fade_advance_config(mano_online_config_modal_t *modal,
                                           float delta) {
    const float target = modal->closing || !modal->open ? 0.0F : 1.0F;
    approach(&modal->fade, target, delta);
}

void mano_online_modal_fade_advance_voices(mano_online_voices_modal_t *modal,
                                           float delta) {
    const float target = modal->closing || !modal->open ? 0.0F : 1.0F;
    approach(&modal->fade, target, delta);
    approach(&modal->confirm_fade, modal->confirm_open ? 1.0F : 0.0F, delta);
}

void mano_online_modal_fade_release_config(mano_online_config_modal_t *modal) {
    modal->open = false;
    modal->closing = false;
    modal->fade = 0.0F;
    modal->provider_open = false;
    modal->model_open = false;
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
    modal->fade = 0.0F;
    modal->confirm_open = false;
    modal->confirm_fade = 0.0F;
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
