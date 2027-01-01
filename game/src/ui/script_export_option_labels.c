#include "manotete/game/ui/script_export_option_labels.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/script_export_layout.h"

const int
    mano_script_export_resolutions[MANO_SCRIPT_EXPORT_RESOLUTION_COUNT][2] = {
        {640, 360},   {854, 480},   {1280, 720},
        {1920, 1080}, {2560, 1440}, {3840, 2160},
};

const int mano_script_export_frame_rates[MANO_SCRIPT_EXPORT_FRAME_RATE_COUNT] =
    {
        24,
        30,
        60,
};

mano_status_t
mano_script_export_option_labels(mano_script_export_option_labels_t *out) {
    mano_text_list_init(&out->resolutions);
    mano_text_list_init(&out->frame_rates);

    const mano_locale_t *locale = mano_locale_instance();

    for (size_t i = 0; i < MANO_SCRIPT_EXPORT_RESOLUTION_COUNT; ++i) {
        const mano_text_result_t label = mano_locale_format(
            locale, "videoExportSize", mano_script_export_resolutions[i][0],
            mano_script_export_resolutions[i][1]);

        if (label.status != MANO_OK ||
            mano_text_list_push(&out->resolutions, label.text,
                                strlen(label.text)) != MANO_OK) {
            free(label.text);
            mano_text_list_destroy(&out->resolutions);
            mano_text_list_destroy(&out->frame_rates);
            return MANO_ERR_ALLOC;
        }

        free(label.text);
    }

    for (size_t i = 0; i < MANO_SCRIPT_EXPORT_FRAME_RATE_COUNT; ++i) {
        const mano_text_result_t label = mano_locale_format(
            locale, "videoExportFpsLabel", mano_script_export_frame_rates[i]);

        if (label.status != MANO_OK ||
            mano_text_list_push(&out->frame_rates, label.text,
                                strlen(label.text)) != MANO_OK) {
            free(label.text);
            mano_text_list_destroy(&out->resolutions);
            mano_text_list_destroy(&out->frame_rates);
            return MANO_ERR_ALLOC;
        }

        free(label.text);
    }

    return MANO_OK;
}
