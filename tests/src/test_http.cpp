#include "manotete/tests/test_http.h"

#include <algorithm>
#include <ranges>
#include <string>
#include <utility>

namespace manotete::tests {
bool has_header(const manotete::engine::online::http_request &request,
                std::string_view name, std::string_view value) {
    return std::ranges::find(request.headers,
                             std::pair<std::string, std::string>{
                                 std::string(name), std::string(value)}) !=
           request.headers.end();
}
} // namespace manotete::tests
