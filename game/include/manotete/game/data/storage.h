#ifndef MANOTETE_GAME_DATA_STORAGE_H
#define MANOTETE_GAME_DATA_STORAGE_H

#include "manotete/game/data/model.h"

namespace manotete::game::data {
class store;

void load_characters(store &data);

void load_maps(store &data);

void load_scripts(store &data);
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_STORAGE_H
