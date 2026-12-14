#ifndef MANOTETE_GAME_VIDEO_EXPORT_VIEW_SWAP_H
#define MANOTETE_GAME_VIDEO_EXPORT_VIEW_SWAP_H

#include <memory>

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
struct script_state;
}

namespace manotete::game::video::export_detail {
/** Points `game.script_view` at one script state for the duration of a block,
    restoring the editor's state even when drawing throws. Ownership moves with
    the pointer, so exactly one owner exists at a time and nothing can delete a
    preview another owner still holds; `owner` must outlive the block. */
class view_swap {
  public:
    view_swap(core::state &game, std::unique_ptr<ui::script_state> &owner);
    ~view_swap();

    view_swap(const view_swap &) = delete;
    view_swap &operator=(const view_swap &) = delete;
    view_swap(view_swap &&) = delete;
    view_swap &operator=(view_swap &&) = delete;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::video::export_detail

#endif // MANOTETE_GAME_VIDEO_EXPORT_VIEW_SWAP_H
