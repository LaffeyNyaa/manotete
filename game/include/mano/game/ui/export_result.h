#pragma once

namespace mano::game::core {
struct state;
}

namespace mano::game::ui::script_export {

/** Reports the finished export job in the editor: a success message carrying
    the saved path, or the shared error dialog naming the localized reason while
    the technical detail and path go to the log. The caller runs it once the
    progress dialog has faded out, so the result never appears under it. */
void report_result(core::state &game);

} // namespace mano::game::ui::script_export
