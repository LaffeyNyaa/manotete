#ifndef MANOTETE_GAME_UI_SCRIPT_EXPORT_OPTION_LABELS_H
#define MANOTETE_GAME_UI_SCRIPT_EXPORT_OPTION_LABELS_H

#include "manotete/game/ui/script_export_internal_types.h"

namespace manotete::game::ui::script_export {
/// Holds the formatted dropdown labels because the settings dialog reads them
/// on every frame; they are rebuilt only when the language changes.
class script_export_option_labels {
  public:
    /// The resolution and frame rate labels in the current language.
    /// @return Borrowed result, or nullptr when none is available.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    static const export_option_labels &labels();

  private:
    /// The one cache the dialog reads from.
    /// @return Borrowed result, or nullptr when none is available.
    static script_export_option_labels &instance();

    export_option_labels cached;
};
} // namespace manotete::game::ui::script_export

#endif // MANOTETE_GAME_UI_SCRIPT_EXPORT_OPTION_LABELS_H
