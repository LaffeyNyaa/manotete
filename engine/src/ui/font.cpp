#include "manotete/engine/ui/font.h"

#include <string>

#include "manotete/engine/ui/font_discovery.h"

namespace manotete::engine::ui {
std::string find_body_path() { return detail::font_discovery::find_body(); }

std::string find_title_path() { return detail::font_discovery::find_title(); }

std::string find_fallback_path() {
    return detail::font_discovery::find_fallback();
}
} // namespace manotete::engine::ui
