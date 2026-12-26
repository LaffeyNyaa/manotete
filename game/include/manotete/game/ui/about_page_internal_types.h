#ifndef MANOTETE_GAME_UI_ABOUT_PAGE_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_ABOUT_PAGE_INTERNAL_TYPES_H

#include <array>
#include <cstddef>
#include <string_view>

namespace manotete::game::ui {
/// Upper bound on the rows the About page can carry, so the row order and the
/// table itself always agree on their size.
inline constexpr std::size_t license_row_capacity = 24;

struct license_row {
    std::string_view key;
    std::string_view spdx;
    std::string_view file;
    bool markdown = false;
};

/// The name and license identifier of the open document, both elided at their
/// own ends when the pane is narrow; a document that is not a license carries
/// no identifier.
struct document_header_text {
    std::string_view name;
    std::string_view spdx;
};

/// The rows this build actually carries: platform filtering leaves the license
/// text of a component that ships nowhere out of the binary, and its row
/// disappears with it. Positions index into the license table.
struct license_row_order {
    std::array<std::size_t, license_row_capacity> index{};
    std::size_t count = 0;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ABOUT_PAGE_INTERNAL_TYPES_H
