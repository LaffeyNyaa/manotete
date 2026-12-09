#pragma once

#include <string>

namespace manotete::engine::core {

/** A glossary term loaded from the translation dictionary. */
struct term {
    std::string source;
    std::string target;
};

} // namespace manotete::engine::core
