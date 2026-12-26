#include "manotete/game/about/document.h"

#include <string>
#include <string_view>

#include "manotete/game/about/document_format.h"
#include "manotete/game/about/embedded_documents.h"

namespace manotete::game::about {
std::string format_license(std::string_view text) {
    return detail::document_format::format_license(text);
}

std::string format_markdown(std::string_view text) {
    return detail::document_format::format_markdown(text);
}

std::string_view embedded_license_text(std::string_view file) {
    return detail::embedded_documents::instance().text(file);
}

bool embedded_license_present(std::string_view file) {
    return detail::embedded_documents::contains(file);
}
} // namespace manotete::game::about
