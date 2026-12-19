#include <algorithm>
#include <cstddef>
#include <exception>
#include <iterator>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/migration.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/storage.h"

namespace manotete::game::data {
namespace {
/// A display name claimed for an entity and the id exempt from the clash
/// check; bundled so a swapped pair cannot compile.
struct name_claim {
    std::string_view name;
    std::string_view except_id;
};

template <typename entity>
bool name_taken(const std::vector<entity> &items, const name_claim &claim) {
    const std::string candidate = name_folded(claim.name);

    if (candidate.empty()) {
        return false;
    }

    return std::ranges::any_of(items, [&](const entity &item) {
        return (claim.except_id.empty() || item.id != claim.except_id) &&
               name_folded(item.name) == candidate;
    });
}

/// The next free name for a new entity: `base`, then `base 2`, `base 3` and so
/// on, so repeated creation never writes a duplicate.
template <typename entity>
std::string free_name(const std::vector<entity> &items,
                      const std::string &base) {
    std::string candidate = base;

    if (!name_taken(items, {.name = candidate, .except_id = {}})) {
        return candidate;
    }

    for (std::size_t suffix = 2;; ++suffix) {
        candidate = base + ' ' + std::to_string(suffix);

        if (!name_taken(items, {.name = candidate, .except_id = {}})) {
            return candidate;
        }
    }
}

/// Replacing the document only after the new one hit the disk keeps an
/// interrupted save from truncating the previous copy.
bool write_document(const std::string &path,
                    const nlohmann::ordered_json &root) {
    try {
        engine::platform::file::write_atomic_text(path, root.dump(4));
    } catch (const std::exception &) {
        return false;
    }

    return true;
}

/// The hidden holding folder under one library root, mirroring the recording
/// library's trash: the scan's glob never reaches into it, so a folder parked
/// there leaves the library at once whatever becomes of its bytes.
constexpr std::string_view library_trash_name = ".trash";

/// One library folder to discard: its root, the folder name and the resolved
/// directory; bundled so a root and a folder can never trade places.
struct library_folder {
    std::string root;
    std::string name;
    std::string directory;
};

/// Takes a library folder out of the library, silently when another window
/// holds it: deleting under a second process is what used to raise a
/// file-error dialog while half-emptying the folder, so the folder is renamed
/// into the hidden trash first and the tree removed from there on a best
/// effort. A rename that fails — the folder itself is held, not just a file
/// inside — keeps the library entry untouched, because discarding it would
/// resurrect the folder on the next launch; the warning `rename` logs is the
/// only trace.
bool discard_library_folder(const library_folder &folder) {
    if (!engine::platform::file::is_directory(folder.directory)) {
        return true;
    }

    const std::string trash = engine::platform::file::join(
        {.directory = folder.root, .name = library_trash_name});

    const bool can_stage = engine::platform::file::is_directory(trash) ||
                           engine::platform::file::make_dir(trash);

    if (!can_stage) {
        return false;
    }

    const std::string staged = engine::platform::file::join({
        .directory = trash,
        .name = engine::platform::file::random_token(8) + "." + folder.name,
    });

    if (!engine::platform::file::rename(
            {.source = folder.directory, .destination = staged})) {
        return false;
    }

    // Leftover bytes of a still-held file wait in the trash for a later sweep;
    // they are invisible to the library and cost nothing to retry.
    std::ignore = engine::platform::file::remove_tree_quiet(staged);

    return true;
}

/// Empties a root's trash; an entry another process still holds is left for
/// the next launch, which is what keeps a second window's open files from
/// feeding an error dialog at every startup.
void sweep_library_trash(const std::string &root) {
    const std::string trash = engine::platform::file::join(
        {.directory = root, .name = library_trash_name});

    if (!engine::platform::file::is_directory(trash)) {
        return;
    }

    for (const std::string &entry : engine::platform::file::entries(
             trash, "*", engine::platform::file::entry_filter::All)) {
        const std::string path =
            engine::platform::file::join({.directory = trash, .name = entry});

        if (engine::platform::file::is_directory(path)) {
            std::ignore = engine::platform::file::remove_tree_quiet(path);
        } else {
            std::ignore = engine::platform::file::remove_quiet(path);
        }
    }
}
} // namespace

struct store::impl {
    std::string user_dir;
    std::vector<character> characters;
    std::vector<map> maps;
    std::vector<script_document> scripts;
    startup_renames load_renames;
};

store::store(const std::string &user) : impl_(std::make_unique<impl>()) {
    impl_->user_dir = user;

    sweep_library_trash(engine::platform::file::join(
        {.directory = user, .name = "characters"}));

    sweep_library_trash(
        engine::platform::file::join({.directory = user, .name = "maps"}));

    sweep_library_trash(
        engine::platform::file::join({.directory = user, .name = "scripts"}));

    load_characters(*this);
    load_maps(*this);
    load_scripts(*this);
    impl_->load_renames = migrate_store(*this);
}

store::~store() = default;

const std::string &store::user_dir() const { return impl_->user_dir; }

std::vector<character> &store::characters() { return impl_->characters; }

const std::vector<character> &store::characters() const {
    return impl_->characters;
}

std::vector<map> &store::maps() { return impl_->maps; }

const std::vector<map> &store::maps() const { return impl_->maps; }

std::vector<script_document> &store::scripts() { return impl_->scripts; }

const std::vector<script_document> &store::scripts() const {
    return impl_->scripts;
}

character &store::character_create() {
    const std::string name = free_name(
        impl_->characters,
        std::string(engine::i18n::tr(engine::i18n::key::characterNew)));

    character &created = impl_->characters.emplace_back();
    created.id = name;
    created.name = name;

    created.color = {140, 160, 255};
    created.gender = gender_kind::Other;
    created.speech_language = tts_language::Original;

    engine::platform::file::make_dir(character_dir(created));
    std::ignore = character_save(created);
    return created;
}

bool store::character_save(const character &character_data) const {
    nlohmann::ordered_json root;
    root.update({{"id", character_data.id}});
    root.update({{"name", character_data.name}});

    const nlohmann::ordered_json color = nlohmann::ordered_json::array({
        character_data.color.at(0),
        character_data.color.at(1),
        character_data.color.at(2),
    });

    root.update({{"color", color}});

    root.update({{"gender", static_cast<int>(character_data.gender)}});

    root.update(
        {{"tts_language", static_cast<int>(character_data.speech_language)}});

    root.update({{"voice", character_data.voice}});
    root.update({{"fish_audio_voice", character_data.fish_audio_voice}});
    root.update({{"persona", character_data.persona}});

    nlohmann::ordered_json expressions = nlohmann::ordered_json::array();

    std::ranges::transform(
        character_data.expressions, std::back_inserter(expressions),
        [](const expression &expression_data) {
            nlohmann::ordered_json item;
            item.update({{"name", expression_data.name}});
            item.update({{"sprite", expression_data.sprite}});
            item.update({{"non_humanoid", expression_data.non_humanoid}});
            return item;
        });

    root.update({{"expressions", std::move(expressions)}});

    nlohmann::ordered_json terms = nlohmann::ordered_json::array();

    std::ranges::transform(character_data.terms, std::back_inserter(terms),
                           [](const term &term_data) {
                               nlohmann::ordered_json item;
                               item.update({{"source", term_data.source}});
                               item.update({{"target", term_data.target}});
                               return item;
                           });

    root.update({{"terms", std::move(terms)}});

    nlohmann::ordered_json presets = nlohmann::ordered_json::array();

    for (const preset &preset_data : character_data.presets) {
        if (presets.size() >= max_presets) {
            break;
        }

        nlohmann::ordered_json item;
        item.update({{"name", preset_data.name}});
        item.update({{"text", preset_data.text}});
        item.update({{"voice", preset_data.voice}});
        presets.push_back(std::move(item));
    }

    root.update({{"presets", std::move(presets)}});

    const std::string path = engine::platform::file::join(
        {.directory = character_dir(character_data), .name = "character.json"});

    return write_document(path, root);
}

bool store::character_delete(std::size_t index) {
    if (index >= impl_->characters.size()) {
        return false;
    }

    if (!discard_library_folder({
            .root = path("characters"),
            .name = impl_->characters.at(index).id,
            .directory = character_dir(impl_->characters.at(index)),
        })) {
        return false;
    }

    impl_->characters.erase(impl_->characters.begin() +
                            static_cast<long>(index));

    return true;
}

map &store::map_create() {
    const std::string name = free_name(
        impl_->maps, std::string(engine::i18n::tr(engine::i18n::key::mapNew)));

    map &created = impl_->maps.emplace_back();
    created.id = name;
    created.name = name;
    created.spawn_scene = std::nullopt;

    engine::platform::file::make_dir(map_dir(created));
    std::ignore = map_save(created);
    return created;
}

bool store::map_save(const map &map_data) const {
    nlohmann::ordered_json root;
    root.update({{"id", map_data.id}});
    root.update({{"name", map_data.name}});
    root.update({{"thumbnail", map_data.thumbnail}});
    root.update({{"background", map_data.background}});

    // -1 is the stored contract value for "no spawn scene".
    root.update(
        {{"spawn_scene", map_data.spawn_scene.value_or(no_spawn_scene_value)}});

    nlohmann::ordered_json scenes = nlohmann::ordered_json::array();

    std::ranges::transform(map_data.scenes, std::back_inserter(scenes),
                           [](const scene &scene_data) {
                               nlohmann::ordered_json item;
                               item.update({{"name", scene_data.name}});
                               item.update({{"image", scene_data.image}});

                               const nlohmann::ordered_json position =
                                   nlohmann::ordered_json::array({
                                       scene_data.position.at(0),
                                       scene_data.position.at(1),
                                       scene_data.position.at(2),
                                   });

                               item.update({{"position", position}});

                               item.update({{"yaw", scene_data.yaw}});

                               item.update(
                                   {{"indoor_echo", scene_data.indoor_echo}});

                               item.update({{"adjacent", scene_data.adjacent}});
                               item.update({{"music_id", scene_data.music_id}});
                               return item;
                           });

    root.update({{"scenes", std::move(scenes)}});

    nlohmann::ordered_json musics = nlohmann::ordered_json::array();

    std::ranges::transform(map_data.musics, std::back_inserter(musics),
                           [](const music_track &music) {
                               nlohmann::ordered_json item;
                               item.update({{"id", music.id}});
                               item.update({{"name", music.name}});
                               item.update({{"rel", music.rel}});
                               item.update({{"gain", music.gain}});
                               item.update({{"global", music.global}});
                               return item;
                           });

    root.update({{"musics", std::move(musics)}});

    const std::string path = engine::platform::file::join(
        {.directory = map_dir(map_data), .name = "map.json"});

    return write_document(path, root);
}

bool store::map_delete(std::size_t index) {
    std::vector<map> &items = impl_->maps;

    if (index >= items.size()) {
        return false;
    }

    const std::string map_id = items.at(index).id;
    const std::vector<script_document> scripts = impl_->scripts;
    std::vector<std::size_t> affected;

    for (std::size_t script_index = 0; script_index < impl_->scripts.size();
         ++script_index) {
        script_document &script = impl_->scripts.at(script_index);

        if (script.map_id != map_id) {
            continue;
        }

        script.map_id.clear();

        for (script_scene_entry &entry : script.scenes) {
            entry.map_scene = std::nullopt;
        }

        affected.push_back(script_index);
    }

    bool saved = true;

    for (const std::size_t script_index : affected) {
        saved = script_save(impl_->scripts.at(script_index)) && saved;
    }

    if (!saved) {
        impl_->scripts = scripts;

        for (const std::size_t script_index : affected) {
            std::ignore = script_save(impl_->scripts.at(script_index));
        }

        return false;
    }

    if (!discard_library_folder({
            .root = path("maps"),
            .name = items.at(index).id,
            .directory = map_dir(items.at(index)),
        })) {
        impl_->scripts = scripts;

        for (const std::size_t script_index : affected) {
            std::ignore = script_save(impl_->scripts.at(script_index));
        }

        return false;
    }

    items.erase(items.begin() + static_cast<long>(index));
    return true;
}

bool store::map_scene_remove(const map_scene_ref &ref) {
    std::vector<map> &items = impl_->maps;

    if (ref.map >= items.size()) {
        return false;
    }

    map &target = items.at(ref.map);

    if (ref.scene >= target.scenes.size()) {
        return false;
    }

    const map original = target;
    const std::string map_id = target.id;
    const std::vector<script_document> scripts = impl_->scripts;
    const int removed = static_cast<int>(ref.scene);
    std::vector<std::size_t> affected;

    target.scene_remove(ref.scene);

    for (std::size_t script_index = 0; script_index < impl_->scripts.size();
         ++script_index) {
        script_document &script = impl_->scripts.at(script_index);

        if (script.map_id != map_id) {
            continue;
        }

        bool changed = false;

        for (script_scene_entry &entry : script.scenes) {
            if (!entry.map_scene.has_value()) {
                continue;
            }

            if (*entry.map_scene == removed) {
                entry.map_scene = std::nullopt;
                changed = true;
            } else if (*entry.map_scene > removed) {
                --*entry.map_scene;
                changed = true;
            }
        }

        if (changed) {
            affected.push_back(script_index);
        }
    }

    bool saved = map_save(target);

    for (const std::size_t script_index : affected) {
        saved = script_save(impl_->scripts.at(script_index)) && saved;
    }

    if (saved) {
        return true;
    }

    items.at(ref.map) = original;
    std::ignore = map_save(original);
    impl_->scripts = scripts;

    for (const std::size_t script_index : affected) {
        std::ignore = script_save(impl_->scripts.at(script_index));
    }

    return false;
}

bool store::character_name_taken(std::string_view name,
                                 std::string_view except_id) const {
    return name_taken(impl_->characters,
                      {.name = name, .except_id = except_id});
}

bool store::map_name_taken(std::string_view name,
                           std::string_view except_id) const {
    return name_taken(impl_->maps, {.name = name, .except_id = except_id});
}

script_document &store::script_create(const std::string &name) {
    script_document &created = impl_->scripts.emplace_back();
    created.id = name;
    created.name = name;
    return created;
}

bool store::script_save(const script_document &script_data) const {
    nlohmann::ordered_json root;
    root.update({{"id", script_data.id}});
    root.update({{"name", script_data.name}});
    root.update({{"map_id", script_data.map_id}});

    nlohmann::ordered_json scenes = nlohmann::ordered_json::array();

    for (const script_scene_entry &entry : script_data.scenes) {
        nlohmann::ordered_json item;
        item.update({{"name", entry.name}});

        // -1 is the stored contract value for "unbound".
        item.update(
            {{"map_scene", entry.map_scene.value_or(no_map_scene_value)}});

        nlohmann::ordered_json lines = nlohmann::ordered_json::array();

        for (const script_line &line : entry.lines) {
            nlohmann::ordered_json line_item;
            line_item.update({{"text", line.text}});
            line_item.update({{"speaker", line.speaker}});
            line_item.update({{"spoken_text", line.spoken_text}});
            line_item.update({{"voice", line.voice}});
            line_item.update({{"voice_ready", line.voice_ready}});
            line_item.update({{"tone", static_cast<int>(line.tone)}});
            line_item.update({{"music_id", line.music_id}});

            nlohmann::ordered_json actors = nlohmann::ordered_json::array();

            for (const script_actor &actor : line.actors) {
                nlohmann::ordered_json actor_item;
                actor_item.update({{"character_id", actor.character_id}});
                actor_item.update({{"expression", actor.expression}});
                actor_item.update({{"position", actor.position}});
                actors.push_back(std::move(actor_item));
            }

            line_item.update({{"actors", std::move(actors)}});
            lines.push_back(std::move(line_item));
        }

        item.update({{"lines", std::move(lines)}});
        scenes.push_back(std::move(item));
    }

    root.update({{"scenes", std::move(scenes)}});

    const std::string directory = script_dir(script_data);
    engine::platform::file::make_dir(directory);

    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = "script.json"});

    return write_document(path, root);
}

bool store::script_delete(std::size_t index) {
    if (index >= impl_->scripts.size()) {
        return false;
    }

    if (!discard_library_folder({
            .root = path("scripts"),
            .name = impl_->scripts.at(index).id,
            .directory = script_dir(impl_->scripts.at(index)),
        })) {
        return false;
    }

    impl_->scripts.erase(impl_->scripts.begin() + static_cast<long>(index));
    return true;
}

const startup_renames &store::load_renames() const {
    return impl_->load_renames;
}

std::string store::path(const std::string &relative) const {
    return engine::platform::file::join(
        {.directory = impl_->user_dir, .name = relative});
}

std::string store::character_dir(const character &character_data) const {
    return path("characters/" + character_data.id);
}

std::string store::map_dir(const map &map_data) const {
    return path("maps/" + map_data.id);
}

std::string store::script_dir(const script_document &script_data) const {
    return path("scripts/" + script_data.id);
}
} // namespace manotete::game::data
