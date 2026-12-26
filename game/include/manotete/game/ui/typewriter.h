#ifndef MANOTETE_GAME_UI_TYPEWRITER_H
#define MANOTETE_GAME_UI_TYPEWRITER_H

#include <cstddef>

namespace manotete::game::ui {
/// Typewriter progress of one dialogue line. Characters appear at a fixed rate
/// and the newest one fades in, so the preview and the played game reveal a
/// line exactly the same way.
struct typewriter {
    /// Code points shown so far; the fractional part fades the edge glyph.
    float shown = 0.0F;

    std::size_t length = 0;

    void reset(std::size_t codepoints);

    void advance(float delta);

    /// @throws std::bad_alloc or std::runtime_error on allocation or teardown
    /// I/O.
    void finish();

    [[nodiscard]] bool complete() const;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_TYPEWRITER_H
