#ifndef MANOTETE_ENGINE_CORE_UTF8_H
#define MANOTETE_ENGINE_CORE_UTF8_H

#include <cstddef>
#include <string>
#include <string_view>

namespace manotete::engine::core {
/// The byte offset just past the code point starting at `offset`; a truncated
/// sequence advances by one byte so callers always make progress.
std::size_t utf8_next(std::string_view text, std::size_t offset);

/// The byte offset of the code point before `offset`, snapping to the start of
/// its lead byte.
std::size_t utf8_previous(std::string_view text, std::size_t offset);

/// The byte length of the code point at the start of `text`; one byte when the
/// sequence is truncated or the view is empty.
std::size_t utf8_step(std::string_view text);

/// One code point decoded from a UTF-8 text; `length` is zero at the end.
struct utf8_codepoint {
    char32_t code = 0;
    std::size_t length = 0;
};

/// Decodes the code point at `offset`. A malformed or truncated sequence
/// decodes as U+FFFD and consumes one byte, so callers always make progress and
/// every decoder in the project agrees on the replacement policy.
utf8_codepoint utf8_decode(std::string_view text, std::size_t offset);

/// Appends `code` as UTF-8. A surrogate or out-of-range code point is written
/// as U+FFFD, so a sanitized value round-trips through `utf8_decode` unchanged,
/// which is what the moderation rewrite needs.
void utf8_append(std::string &text, char32_t code);

/// The code point count of `text`.
std::size_t utf8_count(std::string_view text);

/// Copies the first `count` code points of `text` into `out`, never splitting
/// one and never writing past `capacity`.
void utf8_prefix(std::string_view text, std::size_t count, char *out,
                 std::size_t capacity);

/// The byte offset of the `index`th code point.
std::size_t utf8_byte_at(std::string_view text, std::size_t index);

/// The number of code points before the byte offset `byte`.
std::size_t utf8_codepoints_before(std::string_view text, std::size_t byte);

/// True for the ASCII characters that separate words; display names compare
/// without folding other code points.
bool ascii_space(char character);

/// `text` without leading and trailing ASCII spaces.
std::string_view trim_ascii(std::string_view text);

/// `character` folded to ASCII lowercase; other code points never fold, which
/// keeps display names comparing byte-wise.
char ascii_lower(char character);

/// `text` with every ASCII letter folded to lowercase.
std::string ascii_lower(std::string_view text);
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_UTF8_H
