#include "manotete/game/script/room_snapshot.h"

#include <algorithm>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/script/room_snapshot_internal_types.h"
#include "manotete/game/script/snapshot_packer.h"

namespace manotete::game::script {
namespace {
using detail::snapshot_packer;

const data::map *find_bound_map(const std::vector<data::map> &maps,
                                std::string_view id) {
    if (id.empty()) {
        return nullptr;
    }

    const auto found = std::ranges::find(maps, id, &data::map::id);
    return found != maps.end() ? &*found : nullptr;
}

const data::script_document *
find_snapshot_script(const room_snapshot_source &source,
                     std::string_view script_name) {
    const std::vector<data::script_document> &scripts = source.scripts;

    auto found =
        std::ranges::find(scripts, script_name, &data::script_document::name);

    if (found == scripts.end()) {
        found =
            std::ranges::find(scripts, script_name, &data::script_document::id);
    }

    return found == scripts.end() ? nullptr : &*found;
}
} // namespace

room_snapshot_source capture_room_snapshot_source(const data::store &data) {
    return {
        .user_dir = data.user_dir(),
        .characters = data.characters(),
        .maps = data.maps(),
        .scripts = data.scripts(),
    };
}

std::vector<room_snapshot_file>
room_snapshot_files(const data::script_document &script,
                    const data::map *bound_map,
                    std::span<const data::character> characters) {
    return snapshot_packer::plan_files(script, bound_map, characters);
}

room_snapshot_result build_room_snapshot(const room_snapshot_source &source,
                                         std::string_view script_name,
                                         const std::string &output_path) {
    const data::script_document *found =
        find_snapshot_script(source, script_name);

    if (found == nullptr) {
        return {
            .status = room_snapshot_status::ScriptMissing,
            .detail = std::string(script_name),
        };
    }

    const data::script_document &script = *found;

    // The script's own snapshot fills the gaps the packer's library leaves: a
    // character the library lost and a bound map it never had travel inside
    // the script, with their files under the script's snapshot folder.
    std::vector<data::character> cast = source.characters;

    for (const data::character &captured : script.snapshot.characters) {
        if (snapshot_packer::find_character(cast, captured.id) == nullptr) {
            cast.push_back(captured);
        }
    }

    const data::map *bound_map = find_bound_map(source.maps, script.map_id);

    if (bound_map == nullptr && script.snapshot.bound_map.has_value()) {
        bound_map = &*script.snapshot.bound_map;
    }

    const std::span<const data::character> characters{cast};

    snapshot_writer writer;

    if (!snapshot_packer::add_snapshot_documents(writer, script, bound_map,
                                                 characters)) {
        return writer.result;
    }

    for (const room_snapshot_file &item :
         room_snapshot_files(script, bound_map, characters)) {
        if (snapshot_packer::failed(writer)) {
            break;
        }

        snapshot_packer::add_snapshot_file(writer, source, item);
    }

    if (snapshot_packer::failed(writer)) {
        return writer.result;
    }

    return snapshot_packer::write_archive(writer, output_path);
}
} // namespace manotete::game::script
