#ifndef MANOTETE_ENGINE_CORE_UTF8_H
#define MANOTETE_ENGINE_CORE_UTF8_H

#include <cstddef>
#include <string>
#include <string_view>

#include "manotete/engine/core/utf8_types.h"

namespace manotete::engine::core {
/// @return Byte offset just past the code point at `offset`; a truncated
/// sequence advances by one byte so callers always make progress.
std::size_t utf8_next(std::string_view text, std::size_t offset);

/// @return Byte offset of the code point before `offset`, snapping to its lead
/// byte.
std::size_t utf8_previous(std::string_view text, std::size_t offset);

/// @return Byte length of the code point at the start of `text`; one byte when
/// truncated or empty.
std::size_t utf8_step(std::string_view text);

/// @param offset Byte offset of the code point to decode.
/// @return The decoded code point and its byte length; malformed or truncated
/// input yields U+FFFD with length 1.
utf8_codepoint utf8_decode(std::string_view text, std::size_t offset);

std::size_t utf8_count(std::string_view text);

/// @param index Code point index.
/// @return Byte offset of that code point.
std::size_t utf8_byte_at(std::string_view text, std::size_t index);

/// @param byte Byte offset to measure up to.
/// @return Number of code points before `byte`.
std::size_t utf8_codepoints_before(std::string_view text, std::size_t byte);

/// @return True for ASCII word separators; display names compare without
/// folding other code points.
bool ascii_space(char character);

/// @return A view of `text` without leading or trailing ASCII spaces.
std::string_view trim_ascii(std::string_view text);

/// Copies `text` with every byte that could drive a terminal or a text layout
/// removed or replaced: C0 controls other than tab and line feed, DEL and the
/// C1 range become `?`; the zero-width and bidirectional format code points are
/// dropped, since they would otherwise order visible text invisibly. Used at
/// the log boundary so network-sourced text cannot inject escape sequences.
/// @throws std::bad_alloc when the returned string grows.
std::string sanitize_display_text(std::string_view text);

/// @return `character` folded to ASCII lowercase, unchanged otherwise.
char ascii_lower(char character);

std::string ascii_lower(std::string_view text);

class utf8 {
  public:
    /// Appends `code` as UTF-8. A surrogate or out-of-range code point is
    /// written as U+FFFD, so a sanitized value round-trips through
    /// `utf8_decode` unchanged, which is what the moderation rewrite needs.
    /// @throws std::bad_alloc when a container or string grows.
    static void utf8_append(std::string &text, char32_t code);

    /// Copies the first `count` code points of `text` into `out`, never
    /// splitting one and never writing past `capacity`.
    static void utf8_prefix(std::string_view text, std::size_t count, char *out,
                            std::size_t capacity);
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_UTF8_H
