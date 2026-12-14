#ifndef MANOTETE_GAME_UI_INPUT_BLOCK_H
#define MANOTETE_GAME_UI_INPUT_BLOCK_H

#include <memory>

namespace manotete::engine::ui {
struct frame_state;
}

namespace manotete::game::ui {
/** Keeps every control drawn inside its scope from reacting, as under a modal
    or a full-screen panel. */
class input_block {
  public:
    explicit input_block(engine::ui::frame_state &frame);
    ~input_block();

    input_block(const input_block &) = delete;
    input_block &operator=(const input_block &) = delete;
    input_block(input_block &&) = delete;
    input_block &operator=(input_block &&) = delete;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_INPUT_BLOCK_H
