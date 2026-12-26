#ifndef MANOTETE_GAME_UI_BAR_READOUTS_H
#define MANOTETE_GAME_UI_BAR_READOUTS_H

#include <cstddef>
#include <string>

#include "manotete/game/ui/label_cache.h"

namespace manotete::game::data {
struct script_document;
struct script_scene_entry;
} // namespace manotete::game::data

namespace manotete::game::ui {
struct script_state;
}

namespace manotete::game::ui::detail {
/// The "3 / 12" captions of the two bar rows, kept between frames because they
/// repeat the same text until navigation moves or the language changes.
class bar_readouts {
  public:
    static bar_readouts &instance();

    /// The caption of one bar row.
    /// @param scene_row True to enable scene row; false to leave it off.
    /// @param index Zero-based index into the surrounding list.
    /// @param total Total count of the surrounding list.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    const std::string &text(bool scene_row, std::size_t index,
                            std::size_t total);

    /// The caption of the row the editor currently shows.
    /// @param state Read-only state consulted for this frame.
    /// @param script Script document being edited or exported.
    /// @param scene Scene identifier selecting the displayed scene.
    /// @param scene_row True to enable scene row; false to leave it off.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static const std::string &readout(const script_state &state,
                                      const data::script_document *script,
                                      const data::script_scene_entry *scene,
                                      bool scene_row);

  private:
    label_cache scene_;
    label_cache line_;
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_BAR_READOUTS_H
