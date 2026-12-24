#ifndef MANOTETE_ENGINE_UI_TEXT_AREA_KEY_HANDLER_H
#define MANOTETE_ENGINE_UI_TEXT_AREA_KEY_HANDLER_H

#include <memory>

namespace manotete::engine::ui {
class frame;
class surface_painter;
class text_area_editor;
struct text_area_session;

/// Internal single-TU component that consumes keys and committed text input
/// for one text area editor, including caret motion and clipboard commands.
class text_area_key_handler {
  public:
    text_area_key_handler(text_area_editor &editor, frame &target,
                          surface_painter *painter, text_area_session &session);

    ~text_area_key_handler();
    text_area_key_handler(const text_area_key_handler &) = delete;
    text_area_key_handler &operator=(const text_area_key_handler &) = delete;
    text_area_key_handler(text_area_key_handler &&) = delete;
    text_area_key_handler &operator=(text_area_key_handler &&) = delete;

    void handle_keys() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_AREA_KEY_HANDLER_H
