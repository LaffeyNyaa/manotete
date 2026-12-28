#include "manotete/game/editor/editor_message_writer.h"

#include <cstddef>
#include <memory>
#include <span>
#include <string_view>
#include <utility>

#include "manotete/engine/core/utf8.h"

namespace manotete::game::editor {
struct editor_message_writer::impl {
    char *message;
    std::size_t capacity;
};

editor_message_writer::editor_message_writer(char *message,
                                             std::size_t capacity)
    : impl_(std::make_unique<impl>(
          impl{.message = message, .capacity = capacity})) {}

editor_message_writer::editor_message_writer(std::span<char> message)
    : editor_message_writer(message.data(), message.size()) {}

editor_message_writer::~editor_message_writer() = default;

editor_message_writer::editor_message_writer(
    editor_message_writer &&) noexcept = default;

editor_message_writer &
editor_message_writer::operator=(editor_message_writer &&) noexcept = default;

void editor_message_writer::set(std::string_view text) {
    if (impl_->message == nullptr || impl_->capacity == 0) {
        return;
    }

    engine::core::utf8::utf8_prefix(text, impl_->capacity - 1U, impl_->message,
                                    impl_->capacity);
}
} // namespace manotete::game::editor
