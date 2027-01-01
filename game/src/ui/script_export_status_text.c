#include "manotete/game/ui/script_export_status_text.h"

#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/video/export_job_types.h"

mano_text_result_t
mano_script_export_status_text(const mano_video_export_settings_t *chosen) {
    const mano_locale_t *locale = mano_locale_instance();

    const mano_text_result_t size = mano_locale_format(
        locale, "videoExportSize", chosen->width, chosen->height);

    if (size.status != MANO_OK) {
        return size;
    }

    const mano_text_result_t info = mano_locale_format(
        locale, "videoExportInfo", size.text, chosen->frame_rate);

    free(size.text);
    return info;
}
