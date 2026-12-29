#ifndef MANO_GAME_UI_SCRIPT_EDIT_DOCUMENT_H
#define MANO_GAME_UI_SCRIPT_EDIT_DOCUMENT_H

#include <stdint.h>

/// One editor operation on the selected scene or line.
typedef enum mano_script_edit_op {
    MANO_SCRIPT_EDIT_OP_ADD = 0,
    MANO_SCRIPT_EDIT_OP_INSERT,
    MANO_SCRIPT_EDIT_OP_DUPLICATE,
    MANO_SCRIPT_EDIT_OP_DELETE,
    MANO_SCRIPT_EDIT_OP_UP,
    MANO_SCRIPT_EDIT_OP_DOWN
} mano_script_edit_op_t;

#endif // MANO_GAME_UI_SCRIPT_EDIT_DOCUMENT_H
