#ifndef MANOTETE_GAME_UI_PANEL_BLOCK_H
#define MANOTETE_GAME_UI_PANEL_BLOCK_H

#include <cstddef>
#include <memory>

namespace manotete::engine::ui {
struct frame_state;
struct rect;
} // namespace manotete::engine::ui

namespace manotete::game::ui {
/** Keeps the controls a dropdown panel covers from taking its clicks while the
    rest of the screen still reacts, so an outside press can close it. */
class panel_block {
  public:
    explicit panel_block(engine::ui::frame_state &frame);
    ~panel_block();

    panel_block(const panel_block &) = delete;
    panel_block &operator=(const panel_block &) = delete;
    panel_block(panel_block &&) = delete;
    panel_block &operator=(panel_block &&) = delete;

    /** Blocks input while the panel of an open dropdown covers the mouse. */
    void cover(bool open, const engine::ui::rect &value_box,
               std::size_t option_count);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PANEL_BLOCK_H
