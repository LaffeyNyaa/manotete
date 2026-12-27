#include <string>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/package_exporter.h"

namespace manotete::game::data {
package_result package_ops::export_map(const store &data, const map &target,
                                       const std::string &output_path) {
    const std::string root = "maps/" + target.id + "/";
    std::vector<std::string> assets;
    assets.push_back(target.thumbnail);

    for (const scene &item : target.scenes) {
        assets.push_back(item.image);
    }

    for (const music_track &item : target.musics) {
        assets.push_back(item.rel);
    }

    return package_exporter::write_entity(data, root, "map.json", "map",
                                          target.id, target.name, assets,
                                          output_path);
}

package_result package_ops::export_character(const store &data,
                                             const character &target,
                                             const std::string &output_path) {
    const std::string root = "characters/" + target.id + "/";
    std::vector<std::string> assets;
    assets.push_back(target.voice);

    for (const expression &item : target.expressions) {
        assets.push_back(item.sprite);
    }

    for (const preset &item : target.presets) {
        assets.push_back(item.voice);
    }

    return package_exporter::write_entity(data, root, "character.json",
                                          "character", target.id, target.name,
                                          assets, output_path);
}
} // namespace manotete::game::data
