#ifndef MANO_ENGINE_UI_TAB_STRIP_WIDGET_TYPES_H
#define MANO_ENGINE_UI_TAB_STRIP_WIDGET_TYPES_H

#include <stddef.h>

/// One tab of a strip: its borrowed label and that label's byte length, so a
/// caller never pairs two parallel arrays by hand.
typedef struct mano_tab_label {
    const char *text;
    size_t size;
} mano_tab_label_t;

#endif // MANO_ENGINE_UI_TAB_STRIP_WIDGET_TYPES_H
