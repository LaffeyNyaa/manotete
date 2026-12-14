#ifndef MANOTETE_ENGINE_CORE_TERM_H
#define MANOTETE_ENGINE_CORE_TERM_H

#include <string>

namespace manotete::engine::core {
/** A glossary term loaded from the translation dictionary. */
struct term {
    std::string source;
    std::string target;
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_TERM_H
