#include "manotete/game/script/snapshot_packer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/script/package_parts.h"
#include "manotete/game/script/room_snapshot.h"

namespace manotete::game::script {
namespace {
namespace archive = engine::platform::archive;
namespace file = engine::platform::file;
} // namespace

const data::character *
snapshot_packer::find_character(std::span<const data::character> characters,
                                std::string_view id) {
    if (id.empty()) {
        return nullptr;
    }

    const auto found = std::ranges::find(characters, id, &data::character::id);
    return found != characters.end() ? &*found : nullptr;
}

const data::expression *
snapshot_packer::matched_expression(const data::character &character,
                                    std::string_view wanted) {
    if (wanted.empty()) {
        return nullptr;
    }

    const auto found = std::ranges::find_if(
        character.expressions, [wanted](const data::expression &item) {
            return item.name == wanted || item.sprite == wanted;
        });

    return found != character.expressions.end() ? &*found : nullptr;
}

std::vector<const data::character *> snapshot_packer::referenced_characters(
    const data::script_document &script,
    std::span<const data::character> characters) {
    std::vector<const data::character *> result;

    const auto note = [&result](const data::character *character) {
        if (character == nullptr) {
            return;
        }

        if (std::ranges::find(result, character) == result.end()) {
            result.push_back(character);
        }
    };

    for (const data::script_scene_entry &scene : script.scenes) {
        for (const data::script_line &line : scene.lines) {
            note(find_character(characters, line.speaker));

            for (const data::script_actor &actor : line.actors) {
                note(find_character(characters, actor.character_id));
            }
        }
    }

    return result;
}

std::vector<room_snapshot_file>
snapshot_packer::plan_files(const data::script_document &script,
                            const data::map *bound_map,
                            std::span<const data::character> characters) {
    std::vector<room_snapshot_file> files;
    std::unordered_map<std::string, std::size_t> index;

    if (bound_map != nullptr) {
        plan_bound_map_files(files, index, *bound_map);
    }

    for (const data::script_scene_entry &scene : script.scenes) {
        for (const data::script_line &line : scene.lines) {
            plan_line_files(files, index, line, characters);
        }
    }

    for (const data::character *character :
         referenced_characters(script, characters)) {
        plan_character_files(files, index, *character);
    }

    return files;
}

bool snapshot_packer::failed(const snapshot_packer::snapshot_writer &writer) {
    return writer.result.status != room_snapshot_status::Ok;
}

void snapshot_packer::plan_file(
    std::vector<room_snapshot_file> &files,
    std::unordered_map<std::string, std::size_t> &index, std::string_view rel,
    bool required) {
    if (rel.empty()) {
        return;
    }

    const std::string key(rel);
    const auto found = index.find(key);

    if (found != index.end()) {
        if (required) {
            files.at(found->second).required = true;
        }

        return;
    }

    index.emplace(key, files.size());
    files.push_back({.rel = key, .required = required});
}

void snapshot_packer::fail(snapshot_packer::snapshot_writer &writer,
                           room_snapshot_status status, std::string detail) {
    if (!failed(writer)) {
        writer.result = {.status = status, .detail = std::move(detail)};
    }
}

bool snapshot_packer::add_entry(snapshot_packer::snapshot_writer &writer,
                                std::string name,
                                std::vector<std::uint8_t> bytes, bool required,
                                std::string_view rel) {
    if (writer.names.contains(name)) {
        return true;
    }

    if (bytes.empty()) {
        if (required) {
            fail(writer, room_snapshot_status::FileMissing, std::string(rel));
        }

        return false;
    }

    if (bytes.size() > net::max_offer_bytes) {
        if (required) {
            fail(writer, room_snapshot_status::FileTooLarge, std::string(rel));
        }

        return false;
    }

    if (writer.entries.size() >= room_snapshot_max_entries) {
        if (required) {
            fail(writer, room_snapshot_status::TooManyFiles, std::string(rel));
        }

        return false;
    }

    if (writer.total > room_snapshot_max_bytes - bytes.size()) {
        if (required) {
            fail(writer, room_snapshot_status::TotalTooLarge, std::string(rel));
        }

        return false;
    }

    writer.total += bytes.size();
    writer.names.emplace(name);

    writer.entries.push_back(
        {.name = std::move(name), .bytes = std::move(bytes)});

    return true;
}

bool snapshot_packer::add_json(snapshot_packer::snapshot_writer &writer,
                               std::string name, const json &document,
                               std::string_view rel) {
    const std::string text = document.dump(4);

    return add_entry(writer, std::move(name),
                     std::vector<std::uint8_t>(text.begin(), text.end()), true,
                     rel);
}

void snapshot_packer::plan_bound_map_files(
    std::vector<room_snapshot_file> &files,
    std::unordered_map<std::string, std::size_t> &index, const data::map &map) {
    for (const data::scene &scene : map.scenes) {
        plan_file(files, index, scene.image, true);
    }

    for (const data::music_track &music : map.musics) {
        plan_file(files, index, music.rel, true);
    }

    plan_file(files, index, map.thumbnail, false);
}

void snapshot_packer::plan_line_files(
    std::vector<room_snapshot_file> &files,
    std::unordered_map<std::string, std::size_t> &index,
    const data::script_line &line,
    std::span<const data::character> characters) {
    if (line.voice_ready) {
        plan_file(files, index, line.voice, true);
    }

    for (const data::script_actor &actor : line.actors) {
        const data::character *character =
            find_character(characters, actor.character_id);

        if (character == nullptr) {
            continue;
        }

        const data::expression *expression =
            matched_expression(*character, actor.expression);

        if (expression != nullptr) {
            plan_file(files, index, expression->sprite, true);
        }
    }
}

void snapshot_packer::plan_character_files(
    std::vector<room_snapshot_file> &files,
    std::unordered_map<std::string, std::size_t> &index,
    const data::character &character) {
    plan_file(files, index, character.voice, false);

    for (const data::expression &expression : character.expressions) {
        plan_file(files, index, expression.sprite, false);
    }

    for (const data::preset &preset : character.presets) {
        plan_file(files, index, preset.voice, false);
    }
}

bool snapshot_packer::add_snapshot_documents(
    snapshot_packer::snapshot_writer &writer,
    const data::script_document &script, const data::map *bound_map,
    std::span<const data::character> characters) {
    const json manifest = json{{"version", 1}, {"script_id", script.id}};

    if (!add_json(writer, std::string(room_snapshot_manifest), manifest,
                  room_snapshot_manifest)) {
        return false;
    }

    const std::string script_rel = "scripts/" + script.id + "/script.json";

    if (!add_json(writer, "data/" + script_rel, script_to_json(script),
                  script_rel)) {
        return false;
    }

    if (bound_map != nullptr) {
        const std::string map_rel = "maps/" + bound_map->id + "/map.json";

        if (!add_json(writer, "data/" + map_rel, map_to_json(bound_map),
                      map_rel)) {
            return false;
        }
    }

    for (const data::character *character :
         referenced_characters(script, characters)) {
        const std::string character_rel =
            "characters/" + character->id + "/character.json";

        if (!add_json(writer, "data/" + character_rel,
                      data::model_json::character_to_json(*character),
                      character_rel)) {
            return false;
        }
    }

    return true;
}

void snapshot_packer::add_snapshot_file(
    snapshot_packer::snapshot_writer &writer,
    const room_snapshot_source &source, const room_snapshot_file &item) {
    if (item.rel.empty() || writer.names.contains("data/" + item.rel)) {
        return;
    }

    if (!archive::archive_io::safe_relative(item.rel)) {
        if (item.required) {
            fail(writer, room_snapshot_status::FileMissing, item.rel);
        }

        return;
    }

    const std::string path = engine::platform::file::join(
        {.directory = source.user_dir, .name = item.rel});

    const std::optional<std::size_t> stat = file::file_io::size(path);

    if (!stat.has_value() || *stat == 0) {
        if (item.required) {
            fail(writer, room_snapshot_status::FileMissing, item.rel);
        }

        return;
    }

    if (*stat > net::max_offer_bytes) {
        if (item.required) {
            fail(writer, room_snapshot_status::FileTooLarge, item.rel);
        }

        return;
    }

    if (!item.required && (writer.entries.size() >= room_snapshot_max_entries ||
                           writer.total > room_snapshot_max_bytes - *stat)) {
        return;
    }

    std::vector<std::uint8_t> bytes;

    try {
        bytes = file::file_io::read(path);
    } catch (...) {
        if (item.required) {
            fail(writer, room_snapshot_status::FileMissing, item.rel);
        }

        return;
    }

    add_entry(writer, "data/" + item.rel, std::move(bytes), item.required,
              item.rel);
}

room_snapshot_result
snapshot_packer::write_archive(const snapshot_packer::snapshot_writer &writer,
                               const std::string &output_path) {
    try {
        if (!archive::archive_io::write(output_path, writer.entries)) {
            return {
                .status = room_snapshot_status::WriteFailed,
                .detail = output_path,
            };
        }
    } catch (...) {
        return {
            .status = room_snapshot_status::WriteFailed,
            .detail = output_path,
        };
    }

    const std::optional<std::size_t> written = file::file_io::size(output_path);

    if (!written.has_value() || *written == 0) {
        return {
            .status = room_snapshot_status::WriteFailed,
            .detail = output_path,
        };
    }

    if (*written > net::max_offer_bytes) {
        return {
            .status = room_snapshot_status::FileTooLarge,
            .detail = output_path,
        };
    }

    return {.status = room_snapshot_status::Ok, .detail = {}};
}
} // namespace manotete::game::script
