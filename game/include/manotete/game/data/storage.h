#ifndef MANOTETE_GAME_DATA_STORAGE_H
#define MANOTETE_GAME_DATA_STORAGE_H

#include "manotete/game/data/model.h"

namespace manotete::game::data {
class store;

class storage_io {
  public:
    static void load_characters(store &data);

    static void load_maps(store &data);
    static void load_scripts(store &data);
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_STORAGE_H
