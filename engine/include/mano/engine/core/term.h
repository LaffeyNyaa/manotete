#pragma once

#include <string>

namespace mano::engine::core {

/** A glossary term loaded from the translation dictionary. */
struct term {
    std::string source;
    std::string target;
};

} // namespace mano::engine::core
