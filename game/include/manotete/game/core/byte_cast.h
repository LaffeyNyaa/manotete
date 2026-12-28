#ifndef MANOTETE_GAME_CORE_BYTE_CAST_H
#define MANOTETE_GAME_CORE_BYTE_CAST_H

namespace manotete::game::core {
/// Views a borrowed buffer as characters for a byte-oriented API that takes
/// `const char *`; the address round-trips through std::bit_cast so no C-style
/// cast or reinterpret_cast appears at the call site.
class byte_cast {
  public:
    static const char *as_chars(const void *data);

    /// The writable counterpart for an API that fills a `char *` buffer.
    static char *as_chars(void *data);
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_BYTE_CAST_H
