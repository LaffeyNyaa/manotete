#ifndef MANO_ENGINE_UI_DROPDOWN_WIDGET_TYPES_H
#define MANO_ENGINE_UI_DROPDOWN_WIDGET_TYPES_H

#include <stddef.h>

/// One option of a dropdown panel: its borrowed text and that text's byte
/// length, so a caller never pairs two parallel arrays by hand.
typedef struct mano_dropdown_option {
    const char *text;
    size_t size;
} mano_dropdown_option_t;

#endif // MANO_ENGINE_UI_DROPDOWN_WIDGET_TYPES_H
