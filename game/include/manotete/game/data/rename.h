#ifndef MANOTETE_GAME_DATA_RENAME_H
#define MANOTETE_GAME_DATA_RENAME_H

#include <cstddef>
#include <string_view>

namespace manotete::game::data {
class store;

/** Renames a character so its id, folder and every reference follow the new
    display name. Returns an empty key on success, otherwise the localized
    error explaining why nothing changed. */
std::string_view character_rename(store &data, std::size_t index,
                                  std::string_view name);

/** Renames a map so its id, folder, script bindings and every stored asset
    path follow the new display name. */
std::string_view map_rename(store &data, std::size_t index,
                            std::string_view name);

/** Renames a script so its id, folder and voice paths follow the new display
    name. */
std::string_view script_rename(store &data, std::size_t index,
                               std::string_view name);
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_RENAME_H
