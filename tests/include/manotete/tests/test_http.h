#ifndef MANOTETE_TESTS_TEST_HTTP_H
#define MANOTETE_TESTS_TEST_HTTP_H

#include <string_view>

#include "manotete/engine/online/http.h"

namespace manotete::tests {
/// True when `request` carries exactly the header `name` with `value`.
bool has_header(const manotete::engine::online::http_request &request,
                std::string_view name, std::string_view value);
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_HTTP_H
