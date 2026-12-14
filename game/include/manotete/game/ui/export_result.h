#ifndef MANOTETE_GAME_UI_EXPORT_RESULT_H
#define MANOTETE_GAME_UI_EXPORT_RESULT_H

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui::script_export {
/** Reports the finished export job in the editor: a success message carrying
    the saved path, or the shared error dialog naming the localized reason while
    the technical detail and path go to the log. The caller runs it once the
    progress dialog has faded out, so the result never appears under it. */
void report_result(core::state &game);
} // namespace manotete::game::ui::script_export

#endif // MANOTETE_GAME_UI_EXPORT_RESULT_H
