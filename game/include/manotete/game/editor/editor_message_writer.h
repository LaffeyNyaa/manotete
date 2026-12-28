#ifndef MANOTETE_GAME_EDITOR_EDITOR_MESSAGE_WRITER_H
#define MANOTETE_GAME_EDITOR_EDITOR_MESSAGE_WRITER_H

#include <cstddef>
#include <memory>
#include <span>
#include <string_view>

namespace manotete::game::editor {
/// Writes a status message into a fixed-length character buffer, cutting it on
/// a UTF-8 code-point boundary so the editor's message field never shows a
/// dangling lead byte.
class editor_message_writer {
  public:
    editor_message_writer(char *message, std::size_t capacity);
    explicit editor_message_writer(std::span<char> message);
    ~editor_message_writer();
    editor_message_writer(editor_message_writer &&) noexcept;
    editor_message_writer &operator=(editor_message_writer &&) noexcept;
    editor_message_writer(const editor_message_writer &) = delete;
    editor_message_writer &operator=(const editor_message_writer &) = delete;

    void set(std::string_view text);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::editor

#endif // MANOTETE_GAME_EDITOR_EDITOR_MESSAGE_WRITER_H
