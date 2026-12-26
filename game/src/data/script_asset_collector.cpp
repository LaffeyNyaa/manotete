#include "manotete/game/data/script_asset_collector.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <unordered_set>
#include <vector>

#include "manotete/game/data/model.h"

namespace manotete::game::data::detail {
struct script_asset_collector::impl {
    /// The assets gathered so far plus the set that keeps a repeated reference
    /// from being listed twice.
    struct collector {
        std::vector<std::string> assets;
        std::unordered_set<std::string> seen;

        void add(const std::string &relative);
    };

    static const map *find_map(const store &data, const std::string &id);

    static const character *find_character(const store &data,
                                           const std::string &id);

    static const expression *find_expression(const character &owner,
                                             const std::string &wanted);

    static void collect_actor_assets(const script_line &line, const store &data,
                                     collector &target);

    static void collect_line_assets(const script_line &line,
                                    const map *bound_map, const store &data,
                                    collector &target);
};

void script_asset_collector::impl::collector::add(const std::string &relative) {
    if (relative.empty() || !seen.insert(relative).second) {
        return;
    }

    assets.push_back(relative);
}

const map *script_asset_collector::impl::find_map(const store &data,
                                                  const std::string &id) {
    const auto found = std::ranges::find(data.maps(), id, &map::id);
    return found != data.maps().end() ? &*found : nullptr;
}

const character *
script_asset_collector::impl::find_character(const store &data,
                                             const std::string &id) {
    const auto found = std::ranges::find(data.characters(), id, &character::id);
    return found != data.characters().end() ? &*found : nullptr;
}

const expression *
script_asset_collector::impl::find_expression(const character &owner,
                                              const std::string &wanted) {
    const auto found = std::ranges::find_if(
        owner.expressions, [&wanted](const expression &item) {
            return item.name == wanted || item.sprite == wanted;
        });

    return found != owner.expressions.end() ? &*found : nullptr;
}

void script_asset_collector::impl::collect_actor_assets(const script_line &line,
                                                        const store &data,
                                                        collector &target) {
    for (const script_actor &actor : line.actors) {
        const character *owner = find_character(data, actor.character_id);

        if (owner == nullptr) {
            continue;
        }

        const expression *sprite = find_expression(*owner, actor.expression);

        if (sprite != nullptr) {
            target.add(sprite->sprite);
        }
    }
}

void script_asset_collector::impl::collect_line_assets(const script_line &line,
                                                       const map *bound_map,
                                                       const store &data,
                                                       collector &target) {
    if (bound_map != nullptr && !line.music_id.empty()) {
        const std::optional<std::size_t> music =
            bound_map->music_index(line.music_id);

        if (music) {
            target.add(bound_map->musics.at(*music).rel);
        }
    }

    collect_actor_assets(line, data, target);

    if (line.voice_ready) {
        target.add(line.voice);
    }
}

std::vector<std::string>
script_asset_collector::collect(const script_document &script,
                                const store &data) {
    impl::collector target;
    const map *bound_map = impl::find_map(data, script.map_id);

    for (const script_scene_entry &entry : script.scenes) {
        if (bound_map != nullptr && entry.map_scene.has_value() &&
            std::cmp_less(*entry.map_scene, bound_map->scenes.size())) {
            target.add(
                bound_map->scenes.at(static_cast<std::size_t>(*entry.map_scene))
                    .image);
        }

        for (const script_line &line : entry.lines) {
            impl::collect_line_assets(line, bound_map, data, target);
        }
    }

    return target.assets;
}
} // namespace manotete::game::data::detail
