#include <string_view>

#include "manotete/game/editor/editor.h"
#include "manotete/game/editor/import_flow.h"
#include "manotete/game/editor/import_internal.h"

namespace manotete::game::core {
void game::start_import(dialog_kind kind, std::string_view path) {
    editor::detail::import_flow{this}.start(kind, path);
}

void game::poll_import() { editor::detail::import_flow{this}.poll(); }
} // namespace manotete::game::core
