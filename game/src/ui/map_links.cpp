#include "manotete/game/ui/map_links.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ranges>
#include <vector>

namespace manotete::game::ui {
bool same_floor(float a, float b) {
    return std::lround(a / data::floor_height) ==
           std::lround(b / data::floor_height);
}

namespace {
bool lists_scene(const data::scene &scene, std::size_t index) {
    return std::ranges::find(scene.adjacent, static_cast<int>(index)) !=
           scene.adjacent.end();
}

bool on_storey(const data::scene &scene, const link_card &card, float floor_y) {
    return card.ghost || same_floor(scene.position.at(1), floor_y);
}
} // namespace

std::vector<link_request> link_requests(const data::map &map_data,
                                        float floor_y,
                                        const std::vector<link_card> &cards) {
    std::vector<link_request> requests;
    const std::size_t count = std::min(map_data.scenes.size(), cards.size());

    for (std::size_t from = 0; from < count; ++from) {
        if (!on_storey(map_data.scenes.at(from), cards.at(from), floor_y)) {
            continue;
        }

        for (std::size_t to = from + 1; to < count; ++to) {
            if (!on_storey(map_data.scenes.at(to), cards.at(to), floor_y)) {
                continue;
            }

            if (!lists_scene(map_data.scenes.at(from), to) &&
                !lists_scene(map_data.scenes.at(to), from)) {
                continue;
            }

            const bool faint =
                !same_floor(map_data.scenes.at(from).position.at(1), floor_y) ||
                !same_floor(map_data.scenes.at(to).position.at(1), floor_y) ||
                cards.at(from).ghost || cards.at(to).ghost;

            requests.push_back({.from = from, .to = to, .faint = faint});
        }
    }

    return requests;
}
} // namespace manotete::game::ui
