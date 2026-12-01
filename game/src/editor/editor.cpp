#include "mano/game/editor/editor.h"

#include <atomic>
#include <cstdio>
#include <exception>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include <SDL3/SDL.h>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/assets/cache.h"
#include "mano/game/data/package.h"
#include "mano/game/ui/error_report.h"

namespace mano::game::editor {

data::character *current_character(core::state &game) {
    const std::size_t index = game.character_editor.character_index;

    if (index >= game.data->characters().size()) {
        return nullptr;
    }

    return &game.data->characters()[index];
}

data::map *current_map(core::state &game) {
    const std::size_t index = game.map_editor.map_index;

    if (index >= game.data->maps().size()) {
        return nullptr;
    }

    return &game.data->maps()[index];
}

data::scene *current_scene(core::state &game) {
    data::map *map_data = current_map(game);

    if (map_data == nullptr ||
        game.map_editor.scene_index >= map_data->scenes.size()) {
        return nullptr;
    }

    return &map_data->scenes[game.map_editor.scene_index];
}

engine::gpu::texture_id resolve_texture(core::state &game,
                                        const char *relative) {
    if (relative == nullptr || relative[0] == '\0') {
        return engine::gpu::texture_none;
    }

    const std::string absolute = core::absolute_path(game, relative);
    return game.assets->texture(absolute);
}

void set_message(char *message, const char *text) {
    if (message == nullptr) {
        return;
    }

    SDL_strlcpy(message, text != nullptr ? text : "", core::message_capacity);
}

namespace {

const char *base_name(const char *path) {
    const char *base = path;

    for (const char *cursor = path; *cursor != '\0'; ++cursor) {
        if (*cursor == '/' || *cursor == '\\') {
            base = cursor + 1;
        }
    }

    return base;
}

} // namespace

void execute_delete(core::state &game) {
    switch (game.delete_type) {
    case core::delete_kind::Character: {
        const std::size_t index = game.delete_index;

        if (index >= game.data->characters().size()) {
            break;
        }

        data::character &character_data = game.data->characters()[index];

        for (const data::expression &expression_data :
             character_data.expressions) {
            forget_texture(game, expression_data.sprite);
        }

        game.data->character_delete(index);
        game.character_editor.character_index = 0;
        break;
    }

    case core::delete_kind::Map: {
        const std::size_t index = game.delete_index;

        if (index >= game.data->maps().size()) {
            break;
        }

        data::map &map_data = game.data->maps()[index];
        forget_texture(game, map_data.thumbnail);

        for (const data::scene &scene_data : map_data.scenes) {
            forget_texture(game, scene_data.image);
        }

        game.map_editor.floor_memory.erase(map_data.id);
        game.data->map_delete(index);
        game.map_editor.map_index = 0;
        break;
    }

    case core::delete_kind::Expression: {
        data::character *character_data = current_character(game);

        if (character_data == nullptr ||
            game.delete_index >= character_data->expressions.size()) {
            break;
        }

        forget_texture(game,
                       character_data->expressions[game.delete_index].sprite);

        data::expression_delete(*game.data, *character_data, game.delete_index);
        game.data->character_save(*character_data);
        break;
    }

    case core::delete_kind::Scene: {
        data::map *map_data = current_map(game);

        if (map_data == nullptr ||
            game.delete_index >= map_data->scenes.size()) {
            break;
        }

        const std::size_t index = game.delete_index;
        const std::string image = map_data->scenes[index].image;

        bool referenced = false;

        for (std::size_t other = 0; other < map_data->scenes.size(); ++other) {
            if (other != index && map_data->scenes[other].image == image) {
                referenced = true;
                break;
            }
        }

        forget_texture(game, image);

        if (!image.empty() && !referenced) {
            engine::platform::file::remove(game.data->path(image));
        }

        map_data->scene_remove(index);

        if (index < game.map_editor.scene_index) {
            --game.map_editor.scene_index;
        }

        if (game.map_editor.scene_index >= map_data->scenes.size()) {
            game.map_editor.scene_index = 0;
        }

        game.map_editor.context_scene_index = -1;
        game.data->map_save(*map_data);
        break;
    }
    case core::delete_kind::None:
        break;
    }
}

std::string unique_file(const char *directory, const char *prefix,
                        const char *extension) {
    if (directory == nullptr) {
        return {};
    }

    for (std::size_t index = 1; index < 100000; ++index) {
        char name[96];

        SDL_snprintf(name, sizeof(name), "%s_%03zu.%s", prefix, index,
                     extension);

        const std::string path = engine::platform::file::join(directory, name);

        if (!engine::platform::file::exists(path)) {
            return path;
        }
    }

    return {};
}

std::string relative_path(const char *category, const char *id,
                          const char *absolute) {
    char buffer[data::path_capacity];

    SDL_snprintf(buffer, sizeof(buffer), "%s/%s/%s", category, id,
                 base_name(absolute));

    return buffer;
}

bool extension_is(const char *path, const char *extension) {
    if (path == nullptr || extension == nullptr) {
        return false;
    }

    const char *dot = SDL_strrchr(path, '.');
    return dot != nullptr && SDL_strcasecmp(dot + 1, extension) == 0;
}

void enter_character_list(core::state &game) {
    game.character_editor = core::character_editor_state{};
    core::set_screen(game, core::screen::CharacterList);
}

void enter_map_list(core::state &game) {
    std::unordered_map<std::string, float> browsed =
        std::move(game.map_editor.floor_memory);

    game.map_editor = core::map_editor_state{};
    game.map_editor.floor_memory = std::move(browsed);
    core::set_screen(game, core::screen::MapList);
}

void forget_texture(core::state &game, const std::string &relative) {
    if (relative.empty()) {
        return;
    }

    const std::string absolute = core::absolute_path(game, relative);
    game.assets->drop(absolute);
}

} // namespace mano::game::editor

namespace mano::game::core {

namespace {

std::string sanitize_component(const std::string &value) {
    std::string result;
    result.reserve(value.size());

    for (const char ch : value) {
        const auto byte = static_cast<unsigned char>(ch);

        const bool unsafe = ch == '<' || ch == '>' || ch == ':' || ch == '"' ||
                            ch == '/' || ch == '\\' || ch == '|' || ch == '?' ||
                            ch == '*' || byte < 0x20;

        result += unsafe ? '_' : ch;
    }

    while (!result.empty() && (result.back() == '.' || result.back() == ' ')) {
        result.pop_back();
    }

    return result;
}

bool has_extension(const std::string &path, const char *extension) {
    const std::string ext(extension);

    return path.size() >= ext.size() &&
           SDL_strcasecmp(path.c_str() + path.size() - ext.size(),
                          ext.c_str()) == 0;
}

void show_package_message(core::state &game, std::string message,
                          core::package_modal modal) {
    game.package_message = std::move(message);
    game.package_modal_active = modal;
}

/** Fills the numbered `%s` of a localized message with an entity name. */
std::string format_name(std::string_view key, const std::string &name) {
    const std::string format(engine::i18n::tr(key));
    char buffer[512];
    SDL_snprintf(buffer, sizeof(buffer), format.c_str(), name.c_str());

    return buffer;
}

void show_export_result(core::state &game, std::string message) {
    if (game.current_screen == screen::MapEdit) {
        editor::set_message(game.map_editor.message.data(), message.c_str());
    } else if (game.current_screen == screen::CharacterEdit) {
        editor::set_message(game.character_editor.message.data(),
                            message.c_str());
    }

    show_package_message(game, std::move(message),
                         core::package_modal::Message);
}

bool package_id_exists(const core::state &game, const std::string &id,
                       bool is_map) {
    if (is_map) {
        for (const data::map &entry : game.data->maps()) {
            if (entry.id == id) {
                return true;
            }
        }

        return false;
    }

    for (const data::character &entry : game.data->characters()) {
        if (entry.id == id) {
            return true;
        }
    }

    return false;
}

void submit_package_probe(core::state &game) {
    core::package_import_job *raw = game.package_job.get();
    raw->finished.store(false, std::memory_order_release);
    raw->stage = core::package_stage::Probe;
    game.package_busy = true;

    const bool submitted = game.tasks->submit(
        [raw]() {
            try {
                const data::package_probe_result result =
                    data::probe_package(raw->path);

                raw->probe_ok = result.ok;
                raw->probe_error = result.error;
                raw->id = result.info.id;
                raw->name = result.info.name;
                raw->probe_is_map = result.info.kind == data::package_kind::Map;
            } catch (const std::exception &) {
                raw->probe_ok = false;

                raw->probe_error = std::string(
                    engine::i18n::tr(engine::i18n::key::packageErrorFormat));
            }

            raw->finished.store(true, std::memory_order_release);
        },

        []() {});

    if (!submitted) {
        game.package_busy = false;
        game.package_job.reset();

        show_package_message(
            game,
            std::string(engine::i18n::tr(engine::i18n::key::errImportFailed)),
            core::package_modal::Import);

        return;
    }
}

void submit_package_import(core::state &game) {
    core::package_import_job *raw = game.package_job.get();
    data::store *store = game.data.get();
    const bool is_map = raw->kind == dialog_kind::MapImport;
    const bool overwrite = raw->overwrite_approved;
    raw->finished.store(false, std::memory_order_release);
    raw->stage = core::package_stage::Import;
    game.package_busy = true;

    const bool submitted = game.tasks->submit(
        [raw, store, is_map, overwrite]() {
            try {
                const data::package_result result =
                    is_map
                        ? data::import_map(*store, raw->path, overwrite,
                                           raw->imported_id)
                        : data::import_character(*store, raw->path, overwrite,
                                                 raw->imported_id);

                raw->import_ok = result.ok;
                raw->import_error = result.error;
            } catch (const std::exception &) {
                raw->import_ok = false;

                raw->import_error = std::string(
                    engine::i18n::tr(engine::i18n::key::packageErrorImport));
            }

            raw->finished.store(true, std::memory_order_release);
        },

        []() {});

    if (!submitted) {
        game.package_busy = false;
        game.package_job.reset();

        show_package_message(
            game,
            std::string(engine::i18n::tr(engine::i18n::key::errImportFailed)),
            core::package_modal::Import);

        return;
    }
}

void invalidate_package_assets(core::state &game, bool is_map,
                               std::size_t index) {
    if (is_map) {
        if (index >= game.data->maps().size()) {
            return;
        }

        const data::map &entry = game.data->maps()[index];

        if (!entry.thumbnail.empty()) {
            game.assets->invalidate(game.data->path(entry.thumbnail));
        }

        for (const data::scene &scene : entry.scenes) {
            if (!scene.image.empty()) {
                game.assets->invalidate(game.data->path(scene.image));
            }
        }

        return;
    }

    if (index >= game.data->characters().size()) {
        return;
    }

    const data::character &entry = game.data->characters()[index];

    for (const data::expression &item : entry.expressions) {
        if (!item.sprite.empty()) {
            game.assets->invalidate(game.data->path(item.sprite));
        }
    }
}

void do_poll_package(core::state &game) {
    core::package_import_job *job = game.package_job.get();

    if (job == nullptr || !job->finished.load(std::memory_order_acquire)) {
        return;
    }

    game.tasks->poll();
    job->finished.store(false, std::memory_order_release);

    const bool is_map = job->kind == dialog_kind::MapImport;

    if (job->stage == core::package_stage::Probe) {
        game.package_busy = false;

        if (!job->probe_ok) {
            std::string error =
                job->probe_error.empty()
                    ? std::string(engine::i18n::tr(
                          engine::i18n::key::packageErrorFormat))
                    : std::move(job->probe_error);

            show_package_message(game, std::move(error),
                                 core::package_modal::Import);

            job->stage = core::package_stage::Done;
            return;
        }

        if (job->probe_is_map != is_map) {
            show_package_message(game,
                                 std::string(engine::i18n::tr(
                                     engine::i18n::key::packageErrorType)),
                                 core::package_modal::Import);

            job->stage = core::package_stage::Done;
            return;
        }

        const bool name_clash =
            is_map ? game.data->map_name_taken(job->name, job->id)
                   : game.data->character_name_taken(job->name, job->id);

        if (name_clash) {
            const std::string_view key =
                is_map ? engine::i18n::key::errNameDuplicateMap
                       : engine::i18n::key::errNameDuplicateCharacter;

            show_package_message(game, format_name(key, job->name),
                                 core::package_modal::Import);

            job->stage = core::package_stage::Done;
            return;
        }

        if (package_id_exists(game, job->id, is_map) &&
            !job->overwrite_approved) {
            const std::string_view key =
                is_map ? engine::i18n::key::dialogOverwriteMap
                       : engine::i18n::key::dialogOverwriteCharacter;

            game.package_overwrite_text = format_name(key, job->name);
            game.package_modal_active = core::package_modal::Overwrite;
            job->stage = core::package_stage::Decision;
            return;
        }

        submit_package_import(game);
        return;
    }

    if (job->stage != core::package_stage::Import) {
        return;
    }

    game.package_busy = false;

    if (!job->import_ok) {
        std::string error = job->import_error.empty()
                                ? std::string(engine::i18n::tr(
                                      engine::i18n::key::packageErrorImport))
                                : std::move(job->import_error);

        show_package_message(game, std::move(error),
                             core::package_modal::Import);

        job->stage = core::package_stage::Done;
        return;
    }

    const std::size_t index =
        is_map ? game.data->map_reload(job->imported_id)
               : game.data->character_reload(job->imported_id);

    if (index == SIZE_MAX) {
        show_package_message(game,
                             std::string(engine::i18n::tr(
                                 engine::i18n::key::packageErrorImport)),
                             core::package_modal::Import);
    } else {
        invalidate_package_assets(game, is_map, index);
        ++game.package_revision;

        show_package_message(
            game,
            std::string(engine::i18n::tr(engine::i18n::key::packageImportOk)),
            core::package_modal::Import);
    }

    job->stage = core::package_stage::Done;
}

void do_package_import(core::state &game, const std::string &path,
                       dialog_kind kind) {
    if (game.package_busy || game.package_job != nullptr ||
        game.import_job != nullptr) {
        return;
    }

    auto job = std::make_unique<core::package_import_job>();
    job->kind = kind;
    job->path = path;
    job->stage = core::package_stage::Probe;
    game.package_job = std::move(job);
    submit_package_probe(game);
}

void show_package_save_error(core::state &game) {
    ui::pump_file_failures(game);

    if (game.error_open) {
        return;
    }

    show_export_result(game, std::string(engine::i18n::tr(
                                 engine::i18n::key::packageErrorSave)));
}

void do_poll_package_export(core::state &game) {
    core::package_export_job *job = game.package_export.get();

    if (job == nullptr || !job->finished.load(std::memory_order_acquire)) {
        return;
    }

    game.tasks->poll();
    game.package_export_busy = false;
    game.package_busy = false;

    const bool ok = job->ok;
    std::string error = std::move(job->error);
    game.package_export.reset();

    if (ok) {
        show_export_result(game, std::string(engine::i18n::tr(
                                     engine::i18n::key::packageExportOk)));

        return;
    }

    ui::pump_file_failures(game);

    if (game.error_open) {
        return;
    }

    if (error.empty()) {
        error =
            std::string(engine::i18n::tr(engine::i18n::key::packageErrorSave));
    }

    show_export_result(game, std::move(error));
}

void do_package_export(core::state &game, const std::string &path,
                       dialog_kind kind) {
    if (game.package_busy) {
        return;
    }

    const bool is_map = kind == dialog_kind::MapExport;

    const char *extension = is_map ? data::map_package_extension
                                   : data::character_package_extension;

    const bool content_uri = path.rfind("content://", 0) == 0;
    std::string target = path;

    if (!content_uri && !has_extension(target, extension)) {
        target += extension;
    }

    auto job = std::make_unique<core::package_export_job>();
    job->kind = kind;
    job->path = target;

    data::map map_snapshot;
    data::character character_snapshot;

    try {
        if (is_map) {
            data::map *map_data = editor::current_map(game);

            if (map_data == nullptr) {
                show_package_save_error(game);
                return;
            }

            game.data->map_save(*map_data);
            map_snapshot = *map_data;
        } else {
            data::character *character_data = editor::current_character(game);

            if (character_data == nullptr) {
                show_package_save_error(game);
                return;
            }

            game.data->character_save(*character_data);
            character_snapshot = *character_data;
        }
    } catch (const std::exception &) {
        show_package_save_error(game);
        return;
    }

    core::package_export_job *raw = job.get();
    data::store *store = game.data.get();
    game.package_export = std::move(job);
    game.package_export_busy = true;
    game.package_busy = true;
    raw->finished.store(false, std::memory_order_release);

    const bool submitted = game.tasks->submit(
        [raw, store, is_map, map_snapshot, character_snapshot]() {
            try {
                const data::package_result result =
                    is_map ? data::export_map(*store, map_snapshot, raw->path)
                           : data::export_character(*store, character_snapshot,
                                                    raw->path);

                raw->ok = result.ok;
                raw->error = result.error;
            } catch (const std::exception &) {
                raw->ok = false;

                raw->error = std::string(
                    engine::i18n::tr(engine::i18n::key::packageErrorSave));
            }

            raw->finished.store(true, std::memory_order_release);
        },

        []() {});

    if (!submitted) {
        game.package_export_busy = false;
        game.package_busy = false;
        game.package_export.reset();

        show_export_result(game, std::string(engine::i18n::tr(
                                     engine::i18n::key::packageErrorSave)));
    }
}

} // namespace

void close_package_modal(core::state &game) {
    const core::package_modal modal = game.package_modal_active;
    game.package_modal_active = core::package_modal::None;

    if (modal == core::package_modal::Overwrite ||
        (game.package_job != nullptr &&
         game.package_job->stage == core::package_stage::Done)) {
        game.package_job.reset();
    }
}

void confirm_package_overwrite(core::state &game) {
    if (game.package_job == nullptr ||
        game.package_job->stage != core::package_stage::Decision) {
        game.package_modal_active = core::package_modal::None;
        return;
    }

    game.package_job->overwrite_approved = true;
    game.package_modal_active = core::package_modal::None;
    submit_package_import(game);
}

std::string package_export_filename(const std::string &name,
                                    const std::string &id,
                                    const char *extension) {
    std::string base = sanitize_component(name);

    if (base.empty()) {
        base = sanitize_component(id);
    }

    return has_extension(base, extension) ? base : base + extension;
}

void start_package_import(state &game, const std::string &path,
                          dialog_kind kind) {
    do_package_import(game, path, kind);
}

void poll_package_import(state &game) { do_poll_package(game); }

void poll_package_export(state &game) { do_poll_package_export(game); }

void export_package(state &game, const std::string &path, dialog_kind kind) {
    do_package_export(game, path, kind);
}

} // namespace mano::game::core
