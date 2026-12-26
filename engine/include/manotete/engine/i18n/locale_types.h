#ifndef MANOTETE_ENGINE_I18N_LOCALE_TYPES_H
#define MANOTETE_ENGINE_I18N_LOCALE_TYPES_H

#include <string>

namespace manotete::engine::i18n {
/// A selectable language: its code and its localized display name.
struct language_option {
    std::string code;
    std::string name;
};
} // namespace manotete::engine::i18n

#endif // MANOTETE_ENGINE_I18N_LOCALE_TYPES_H
