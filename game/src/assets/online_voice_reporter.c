#include "manotete/game/assets/online_voice_reporter.h"

#include <string.h>

#include "manotete/engine/i18n/locale.h"

void mano_asset_online_voice_report_error(char *error, size_t capacity,
                                          const char *reason) {
    if (error == NULL || capacity == 0U || reason == NULL) {
        return;
    }

    const char *localized =
        mano_locale_tr(mano_locale_instance(), reason, strlen(reason));

    if (localized == NULL) {
        localized = reason;
    }

    const size_t size = strlen(localized);

    if (size >= capacity) {
        memcpy(error, localized, capacity - 1U);
        error[capacity - 1U] = '\0';
        return;
    }

    memcpy(error, localized, size + 1U);
}
