#ifndef MANOTETE_ENGINE_CORE_UTF8_TYPES_H
#define MANOTETE_ENGINE_CORE_UTF8_TYPES_H

#include <cstddef>

namespace manotete::engine::core {
/// One code point decoded from a UTF-8 text; `length` is zero at the end.
struct utf8_codepoint {
    char32_t code = 0;
    std::size_t length = 0;
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_UTF8_TYPES_H
