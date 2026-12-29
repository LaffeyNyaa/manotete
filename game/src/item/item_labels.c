#include "manotete/game/item/item_labels.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/item/item_types.h"

#include "locales_embedded.h"

// Owned text members are NULL when empty, while a `%s` argument must be a
// valid NUL-terminated text, so every member reaches the template through here.
static const char *text_or_empty(const char *text) {
    return text != NULL ? text : "";
}

static mano_text_result_t failed_text(mano_status_t status) {
    const mano_text_result_t result = {status, NULL};
    return result;
}

mano_text_result_t mano_item_location_text(const mano_item_location_t *where,
                                           const char *scene_name,
                                           size_t scene_name_size) {
    if (where == NULL || (scene_name == NULL && scene_name_size != 0U)) {
        return failed_text(MANO_ERR_INVALID);
    }

    const mano_locale_t *locale = mano_locale_instance();

    if (locale == NULL) {
        return failed_text(MANO_ERR_ALLOC);
    }

    switch (where->kind) {
    case MANO_ITEM_LOCATION_SCENE: {
        if (scene_name_size != 0U) {
            return mano_locale_format(locale,
                                      mano_i18n_embedded_key_itemLocationScene,
                                      text_or_empty(scene_name));
        }

        char number[16];

        const int length =
            snprintf(number, sizeof(number), "%" PRId32, where->scene);

        if (length <= 0 || (size_t)length >= sizeof(number)) {
            return failed_text(MANO_ERR_RANGE);
        }

        return mano_locale_format(
            locale, mano_i18n_embedded_key_itemLocationScene, number);
    }

    case MANO_ITEM_LOCATION_UNIQUE_ROLE: {
        const char *role = where->character_name != NULL
                               ? where->character_name
                               : text_or_empty(where->character_id);

        return mano_locale_format(
            locale, mano_i18n_embedded_key_itemLocationUniqueRole, role);
    }

    case MANO_ITEM_LOCATION_PLAYER: {
        if (where->nickname == NULL) {
            return mano_locale_format(locale, "%s",
                                      text_or_empty(where->character_name));
        }

        if (where->character_name == NULL) {
            return mano_locale_format(locale, "%s", where->nickname);
        }

        return mano_locale_format(locale,
                                  mano_i18n_embedded_key_itemLocationPlayer,
                                  where->nickname, where->character_name);
    }
    }

    const mano_text_result_t empty = {MANO_OK, NULL};

    return empty;
}

mano_text_result_t mano_item_event_text(const mano_item_action_event_t *event) {
    if (event == NULL) {
        return failed_text(MANO_ERR_INVALID);
    }

    const mano_locale_t *locale = mano_locale_instance();

    if (locale == NULL) {
        return failed_text(MANO_ERR_ALLOC);
    }

    const bool has_description = event->item_description != NULL;

    switch (event->kind) {
    case MANO_ITEM_ACTION_SHOW:
        if (event->actor_nickname != NULL) {
            if (!has_description) {
                return mano_locale_format(
                    locale, mano_i18n_embedded_key_itemActionShowNick,
                    event->actor_nickname, text_or_empty(event->actor_name),
                    text_or_empty(event->item_name));
            }

            return mano_locale_format(
                locale, mano_i18n_embedded_key_itemActionShowNickDescription,
                event->actor_nickname, text_or_empty(event->actor_name),
                text_or_empty(event->item_name),
                text_or_empty(event->item_description));
        }

        if (!has_description) {
            return mano_locale_format(locale,
                                      mano_i18n_embedded_key_itemActionShow,
                                      text_or_empty(event->actor_name),
                                      text_or_empty(event->item_name));
        }

        return mano_locale_format(
            locale, mano_i18n_embedded_key_itemActionShowDescription,
            text_or_empty(event->actor_name), text_or_empty(event->item_name),
            text_or_empty(event->item_description));

    case MANO_ITEM_ACTION_GIVE:
        if (event->view == MANO_ITEM_ACTION_VIEW_TARGET) {
            return mano_locale_format(
                locale, mano_i18n_embedded_key_itemActionGiveTarget,
                text_or_empty(event->actor_name),
                text_or_empty(event->item_name));
        }

        return mano_locale_format(
            locale, mano_i18n_embedded_key_itemActionGiveActor,
            text_or_empty(event->item_name), text_or_empty(event->target_name));

    case MANO_ITEM_ACTION_DROP:
        return mano_locale_format(locale,
                                  mano_i18n_embedded_key_itemActionDrop);

    case MANO_ITEM_ACTION_SEARCH:
        if (event->found) {
            return mano_locale_format(locale,
                                      mano_i18n_embedded_key_itemActionSearch,
                                      text_or_empty(event->item_name));
        }

        return mano_locale_format(
            locale, mano_i18n_embedded_key_itemActionSearchNothing);
    }

    const mano_text_result_t empty = {MANO_OK, NULL};

    return empty;
}
