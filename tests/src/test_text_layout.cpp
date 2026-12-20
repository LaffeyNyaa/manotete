#include "manotete/tests/test_text_layout.h"

#include <utility>

namespace manotete::tests {
manotete::engine::ui::text_detail::text_layout
make_layout(std::vector<std::string> lines,
            std::vector<std::size_t> line_starts) {
    manotete::engine::ui::text_detail::text_layout layout;
    layout.lines = std::move(lines);
    layout.line_starts = std::move(line_starts);
    return layout;
}
} // namespace manotete::tests
