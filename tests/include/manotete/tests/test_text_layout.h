#ifndef MANOTETE_TESTS_TEST_TEXT_LAYOUT_H
#define MANOTETE_TESTS_TEST_TEXT_LAYOUT_H

#include <cstddef>
#include <string>
#include <vector>

#include "manotete/engine/ui/text_layout.h"

namespace manotete::tests {
/// A layout whose rows are plain slices of the run, as an unwrapped area
/// produces them.
manotete::engine::ui::text_detail::text_layout
make_layout(std::vector<std::string> lines,
            std::vector<std::size_t> line_starts);
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_TEXT_LAYOUT_H
