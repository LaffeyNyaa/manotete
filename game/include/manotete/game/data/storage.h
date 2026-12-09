#pragma once

#include "manotete/game/data/model.h"

namespace manotete::game::data {

class store;

/** Loads all characters stored under the user directory. */
void load_characters(store &data);

/** Loads all maps stored under the user directory. */
void load_maps(store &data);

/** Loads all scripts stored under the user directory. */
void load_scripts(store &data);

} // namespace manotete::game::data
