#include "manotete/game/data/character.h"

#include <cstddef>
#include <string>
#include <utility>

namespace manotete::game::data {
expression &character::expression_add(const std::string &expression_name,
                                      const std::string &expression_sprite) {
    expressions.push_back(
        expression{.name = expression_name, .sprite = expression_sprite});

    return expressions.back();
}

void character::expression_remove(std::size_t index) {
    if (index >= expressions.size()) {
        return;
    }

    expressions.erase(expressions.begin() + static_cast<long>(index));
}

void character::expression_move(std::size_t from, std::size_t to) {
    if (from >= expressions.size() || to >= expressions.size() || from == to) {
        return;
    }

    expression moved = expressions.at(from);
    expressions.erase(expressions.begin() + static_cast<long>(from));

    expressions.insert(expressions.begin() + static_cast<long>(to),
                       std::move(moved));
}

term *character::term_add() {
    if (terms.size() >= term_capacity) {
        return nullptr;
    }

    terms.emplace_back();
    return &terms.back();
}

void character::term_remove(std::size_t index) {
    if (index >= terms.size()) {
        return;
    }

    terms.erase(terms.begin() + static_cast<long>(index));
}

preset *character::preset_add() {
    if (presets.size() >= max_presets) {
        return nullptr;
    }

    presets.emplace_back();
    return &presets.back();
}

void character::preset_remove(std::size_t index) {
    if (index >= presets.size()) {
        return;
    }

    presets.erase(presets.begin() + static_cast<long>(index));
}
} // namespace manotete::game::data
