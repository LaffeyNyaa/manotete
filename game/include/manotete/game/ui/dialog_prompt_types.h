#ifndef MANO_GAME_UI_DIALOG_PROMPT_TYPES_H
#define MANO_GAME_UI_DIALOG_PROMPT_TYPES_H

#include <stdbool.h>
#include <stddef.h>

/// Copy and buttons of a centered prompt dialog: a title bar, a scrolling
/// body and a pinned footer whose confirm button sits left of Cancel.
/// Produce it through a designated initializer; `cancel`, `danger` and
/// `confirm_disabled` default to false.
typedef struct mano_dialog_prompt {
    const char *title;
    size_t title_size;
    const char *text;
    size_t text_size;
    const char *confirm;
    size_t confirm_size;
    bool danger;
    bool cancel;

    /// Paints Confirm dimmed and ignores Enter and clicks until cleared.
    bool confirm_disabled;
} mano_dialog_prompt_t;

#endif // MANO_GAME_UI_DIALOG_PROMPT_TYPES_H
