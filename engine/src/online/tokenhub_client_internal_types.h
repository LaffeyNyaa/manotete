#ifndef MANOTETE_ENGINE_ONLINE_TOKENHUB_CLIENT_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_ONLINE_TOKENHUB_CLIENT_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::engine::online {
/// One language the TokenHub endpoint accepts as a translation target: the
/// English name the settings store and the code the request carries.
struct language_code {
    std::string_view name;
    std::string_view code;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_TOKENHUB_CLIENT_INTERNAL_TYPES_H
