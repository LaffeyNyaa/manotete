#include "manotete/game/data/store.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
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
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/migration.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script_json.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/stale_temp_sweep.h"
#include "manotete/game/data/storage.h"
#include "manotete/game/data/storage_json.h"

namespace manotete::game::data {
namespace {
/// The hidden holding folder under one library root, mirroring the recording
/// library's trash: the scan's glob never reaches into it, so a folder parked
/// there leaves the library at once whatever becomes of its bytes.
constexpr std::string_view library_trash_name = ".trash";

/// One hour: long past any live staging, since a save or import completes in
/// seconds, so a leftover this old cannot belong to a running instance.
constexpr std::int64_t stale_staging_age_seconds = 3600;

/// How deep the startup sweep walks under the user directory: a staged save
/// sits beside the file it replaces, which is at most a folder or two below the
/// root.
constexpr std::size_t library_sweep_depth = 3U;

/// The throwaway names the game itself writes under the user directory: a
/// staged save, a script import's staging folder, a package import's staging
/// and backup folders, and a room's script snapshot folder. Each carries the
/// 16-digit token `random_token` writes, so the match is exact and no library
/// file can ever satisfy one.
constexpr std::array staging_rules = std::to_array<stale_entry_rule>({
    {
        .prefix = ".",
        .marker = ".tmp_",
        .suffix = "",
        .token_length = 16U,
        .head_token_length = 0U,
        .directory = false,
        .min_age_seconds = stale_staging_age_seconds,
    },
    {
        .prefix = ".manotetescript_import_",
        .marker = "",
        .suffix = "",
        .token_length = 16U,
        .head_token_length = 0U,
        .directory = true,
        .min_age_seconds = stale_staging_age_seconds,
    },
    {
        .prefix = ".manoteteimport_",
        .marker = "",
        .suffix = "",
        .token_length = 16U,
        .head_token_length = 0U,
        .directory = true,
        .min_age_seconds = stale_staging_age_seconds,
    },
    {
        .prefix = ".manotetebackup_",
        .marker = "",
        .suffix = "",
        .token_length = 16U,
        .head_token_length = 0U,
        .directory = true,
        .min_age_seconds = stale_staging_age_seconds,
    },
    {
        .prefix = ".manotete_room_scripts_",
        .marker = "",
        .suffix = "",
        .token_length = 16U,
        .head_token_length = 0U,
        .directory = true,
        .min_age_seconds = stale_staging_age_seconds,
    },
});
} // namespace

struct store::impl {
    /// A display name claimed for an entity and the id exempt from the clash
    /// check; bundled so a swapped pair cannot compile.
    struct name_claim {
        std::string_view name;
        std::string_view except_id;
    };

    /// One library folder to discard: its root, the folder name and the
    /// resolved directory; bundled so a root and a folder can never trade
    /// places.
    struct library_folder {
        std::string root;
        std::string name;
        std::string directory;
    };

    std::string user_dir;
    std::vector<character> characters;
    std::vector<map> maps;
    std::vector<script_document> scripts;
    startup_renames load_renames;

    /// @param items Read-only std::vector<entity> borrowed for the call.
    /// @param claim Read-only name_claim borrowed for the call.
    /// @return True when another entry already folds to the claimed name.
    /// @throws std::bad_alloc when a folded name allocates.
    template <typename entity>
    static bool name_taken(const std::vector<entity> &items,
                           const name_claim &claim) {
        const std::string candidate = name_folded(claim.name);

        if (candidate.empty()) {
            return false;
        }

        return std::ranges::any_of(items, [&](const entity &item) {
            return (claim.except_id.empty() || item.id != claim.except_id) &&
                   name_folded(item.name) == candidate;
        });
    }

    /// The next free name for a new entity: `base`, then `base 2`, `base 3` and
    /// so on, so repeated creation never writes a duplicate.
    /// @param items Read-only std::vector<entity> borrowed for the call.
    /// @param base Base progress or value before this stage is added.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    template <typename entity>
    static std::string free_name(const std::vector<entity> &items,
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
    /// @param path Game-form path using forward slashes.
    /// @param root Root JSON object or directory the walk starts from.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when a document or path allocates.
    static bool write_document(const std::string &path,
                               const nlohmann::ordered_json &root);

    /// Takes a library folder out of the library, silently when another window
    /// holds it: deleting under a second process is what used to raise a
    /// file-error dialog while half-emptying the folder, so the folder is
    /// renamed into the hidden trash first and the tree removed from there on a
    /// best effort. A rename that fails — the folder itself is held, not just a
    /// file inside — keeps the library entry untouched, because discarding it
    /// would resurrect the folder on the next launch; the warning `rename` logs
    /// is the only trace.
    /// @param folder Read-only library_folder borrowed for the call.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when a path or token allocates.
    static bool discard_library_folder(const library_folder &folder);

    /// Empties a root's trash; an entry another process still holds is left for
    /// the next launch, which is what keeps a second window's open files from
    /// feeding an error dialog at every startup.
    /// @param root Root JSON object or directory the walk starts from.
    /// @throws std::bad_alloc when a path or entry name allocates.
    static void sweep_library_trash(const std::string &root);

    /// Puts the scripts back to their pre-edit snapshot and rewrites every
    /// affected one, so a failed map edit leaves no half-applied script state.
    /// @param data Store holding the in-memory library and its documents.
    /// @param scripts Pre-edit script snapshots used to restore state.
    /// @param affected Read-only std::vector<std::size_t> borrowed for the
    /// call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void restore_scripts(store &data,
                                const std::vector<script_document> &scripts,
                                const std::vector<std::size_t> &affected);
};

bool store::impl::write_document(const std::string &path,
                                 const nlohmann::ordered_json &root) {
    try {
        engine::platform::file::file_io::write_atomic_text(path, root.dump(4));
    } catch (const std::exception &) {
        return false;
    }

    return true;
}

bool store::impl::discard_library_folder(const library_folder &folder) {
    if (!engine::platform::file::file_io::is_directory(folder.directory)) {
        return true;
    }

    const std::string trash = engine::platform::file::join(
        {.directory = folder.root, .name = library_trash_name});

    const bool can_stage =
        engine::platform::file::file_io::is_directory(trash) ||
        engine::platform::file::file_io::make_dir(trash);

    if (!can_stage) {
        return false;
    }

    const std::string staged = engine::platform::file::join({
        .directory = trash,
        .name = engine::platform::file::file_io::random_token(8) + "." +
                folder.name,
    });

    if (!engine::platform::file::file_io::rename(
            {.source = folder.directory, .destination = staged})) {
        return false;
    }

    // Leftover bytes of a still-held file wait in the trash for a later sweep;
    // they are invisible to the library and cost nothing to retry.
    std::ignore = engine::platform::file::file_io::remove_tree_quiet(staged);

    return true;
}

void store::impl::sweep_library_trash(const std::string &root) {
    const std::string trash = engine::platform::file::join(
        {.directory = root, .name = library_trash_name});

    if (!engine::platform::file::file_io::is_directory(trash)) {
        return;
    }

    for (const std::string &entry : engine::platform::file::file_io::entries(
             trash, "*", engine::platform::file::entry_filter::All)) {
        const std::string path =
            engine::platform::file::join({.directory = trash, .name = entry});

        if (engine::platform::file::file_io::is_directory(path)) {
            std::ignore =
                engine::platform::file::file_io::remove_tree_quiet(path);
        } else {
            std::ignore = engine::platform::file::file_io::remove_quiet(path);
        }
    }
}

void store::impl::restore_scripts(store &data,
                                  const std::vector<script_document> &scripts,
                                  const std::vector<std::size_t> &affected) {
    data.scripts() = scripts;

    for (const std::size_t script_index : affected) {
        std::ignore = data.script_save(data.scripts().at(script_index));
    }
}

store::store(const std::string &user) : impl_(std::make_unique<impl>()) {
    impl_->user_dir = user;

    impl::sweep_library_trash(engine::platform::file::join(
        {.directory = user, .name = "characters"}));

    impl::sweep_library_trash(
        engine::platform::file::join({.directory = user, .name = "maps"}));

    impl::sweep_library_trash(
        engine::platform::file::join({.directory = user, .name = "scripts"}));

    // A save killed between its staged write and its rename leaves the staged
    // sibling behind forever, because nothing else knows that name. The sweep
    // runs once here, only reaches names a staged save or an interrupted
    // import produces, only inside this user directory, and skips anything
    // younger than an hour so a second instance's live staging survives.
    for (const stale_entry_rule &rule : staging_rules) {
        std::ignore =
            stale_temp_sweep::sweep_tree(user, rule, library_sweep_depth);
    }

    storage_io::load_characters(*this);
    storage_io::load_maps(*this);
    storage_io::load_scripts(*this);
    impl_->load_renames = store::migrate_store(*this);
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
    const std::string name = impl::free_name(
        impl_->characters,
        std::string(engine::i18n::tr(engine::i18n::key::characterNew)));

    character &created = impl_->characters.emplace_back();
    created.id = name;
    created.name = name;

    created.color = {140, 160, 255};
    created.gender = gender_kind::Other;
    created.speech_language = tts_language::Original;

    engine::platform::file::file_io::make_dir(character_dir(created));
    std::ignore = character_save(created);
    return created;
}

bool store::character_save(const character &character_data) const {
    const nlohmann::ordered_json root =
        model_json::character_to_json(character_data);

    const std::string path = engine::platform::file::join(
        {.directory = character_dir(character_data), .name = "character.json"});

    return impl::write_document(path, root);
}

bool store::character_delete(std::size_t index) {
    if (index >= impl_->characters.size()) {
        return false;
    }

    if (!impl::discard_library_folder({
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
    const std::string name = impl::free_name(
        impl_->maps, std::string(engine::i18n::tr(engine::i18n::key::mapNew)));

    map &created = impl_->maps.emplace_back();
    created.id = name;
    created.name = name;
    created.spawn_scene = std::nullopt;

    engine::platform::file::file_io::make_dir(map_dir(created));
    std::ignore = map_save(created);
    return created;
}

bool store::map_save(const map &map_data) const {
    const nlohmann::ordered_json root =
        storage_detail::map_document_to_json(map_data);

    const std::string path = engine::platform::file::join(
        {.directory = map_dir(map_data), .name = "map.json"});

    return impl::write_document(path, root);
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
            entry.indoor_echo = false;
        }

        affected.push_back(script_index);
    }

    bool saved = true;

    for (const std::size_t script_index : affected) {
        saved = script_save(impl_->scripts.at(script_index)) && saved;
    }

    if (!saved) {
        impl::restore_scripts(*this, scripts, affected);
        return false;
    }

    if (!impl::discard_library_folder({
            .root = path("maps"),
            .name = items.at(index).id,
            .directory = map_dir(items.at(index)),
        })) {
        impl::restore_scripts(*this, scripts, affected);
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
                entry.indoor_echo = false;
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
    impl::restore_scripts(*this, scripts, affected);

    return false;
}

bool store::map_scene_echo_changed(const map_scene_ref &ref, bool indoor_echo) {
    if (ref.map >= impl_->maps.size()) {
        return false;
    }

    const std::string map_id = impl_->maps.at(ref.map).id;
    const std::vector<script_document> scripts = impl_->scripts;
    std::vector<std::size_t> affected;

    for (std::size_t script_index = 0; script_index < impl_->scripts.size();
         ++script_index) {
        script_document &script = impl_->scripts.at(script_index);

        if (script.map_id != map_id) {
            continue;
        }

        bool changed = false;

        for (script_scene_entry &entry : script.scenes) {
            if (entry.map_scene.has_value() &&
                std::cmp_equal(*entry.map_scene, ref.scene) &&
                entry.indoor_echo != indoor_echo) {
                entry.indoor_echo = indoor_echo;
                changed = true;
            }
        }

        if (changed) {
            affected.push_back(script_index);
        }
    }

    bool saved = true;

    for (const std::size_t script_index : affected) {
        saved = script_save(impl_->scripts.at(script_index)) && saved;
    }

    if (!saved) {
        impl::restore_scripts(*this, scripts, affected);
    }

    return saved;
}

bool store::character_name_taken(std::string_view name,
                                 std::string_view except_id) const {
    return impl::name_taken(impl_->characters,
                            {.name = name, .except_id = except_id});
}

bool store::map_name_taken(std::string_view name,
                           std::string_view except_id) const {
    return impl::name_taken(impl_->maps,
                            {.name = name, .except_id = except_id});
}

script_document &store::script_create(const std::string &name) {
    script_document &created = impl_->scripts.emplace_back();
    created.id = name;
    created.name = name;
    return created;
}

bool store::script_save(script_document &script_data) {
    // The snapshot merge runs before the stored document so the sidecars and
    // the script land in step; a merge failure still saves the script itself.
    std::ignore = script_snapshot_io::script_snapshot_sync(*this, script_data);
    const script_document &stored = script_data;
    return script_save(stored);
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

        item.update({{"indoor_echo", entry.indoor_echo}});

        nlohmann::ordered_json lines = nlohmann::ordered_json::array();

        for (const script_line &line : entry.lines) {
            nlohmann::ordered_json line_item = script_json::line_to_json(line);

            line_item.update(
                {{"actors", script_json::line_actors_to_json(line)}});

            lines.push_back(std::move(line_item));
        }

        item.update({{"lines", std::move(lines)}});
        scenes.push_back(std::move(item));
    }

    root.update({{"scenes", std::move(scenes)}});

    const std::string directory = script_dir(script_data);
    engine::platform::file::file_io::make_dir(directory);

    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = "script.json"});

    return impl::write_document(path, root);
}

bool store::script_delete(std::size_t index) {
    if (index >= impl_->scripts.size()) {
        return false;
    }

    if (!impl::discard_library_folder({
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
    if (!engine::platform::archive::archive_io::safe_relative(relative)) {
        return {};
    }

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
