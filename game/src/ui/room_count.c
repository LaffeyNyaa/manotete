#include "manotete/game/ui/room_count.h"

#include <stdio.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"

mano_text_result_t mano_format_room_count(unsigned present, unsigned limit) {
    char *text = malloc(32U);

    if (text == NULL) {
        return (mano_text_result_t){.status = MANO_ERR_ALLOC, .text = NULL};
    }

    snprintf(text, 32U, "%u/%u", present, limit);
    return (mano_text_result_t){.status = MANO_OK, .text = text};
}
