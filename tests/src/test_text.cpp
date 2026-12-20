#include "manotete/tests/test_text.h"

namespace manotete::tests {
std::string repeated(std::string_view unit, std::size_t count) {
    std::string text;
    text.reserve(unit.size() * count);

    for (std::size_t index = 0; index < count; ++index) {
        text += unit;
    }

    return text;
}
} // namespace manotete::tests
