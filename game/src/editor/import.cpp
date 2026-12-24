#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/data/script.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/editor/import_internal.h"

namespace manotete::game::editor {
namespace {
std::string file_name(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

/// What a finished job applies to: the data the conversion belongs to, plus the
/// flags that decide which parts of it the commit has to save.
struct import_owner {
    data::character *character_data = nullptr;
    data::map *map_data = nullptr;
    data::script_document *script_data = nullptr;
    std::string *relative = nullptr;
    std::string_view category;
    std::string_view id;
    bool save_character = false;
    bool save_map = false;
    bool save_script = false;
    bool forget = false;
    bool music = false;
    bool preset_voice = false;
};

/// Where a picked file lands: the directory, the fixed name or generated stem
/// the kind calls for, and the prefix a random name starts with. `name` may
/// view `generated_name`; the spec lives only through target resolution, so
/// the view never outlives the string it points into.
struct import_target_spec {
    std::string directory;
    std::string generated_name;
    std::string_view name;
    std::string_view prefix;
};

struct import_flow;
struct import_kind_entry;

const import_kind_entry *identify_target(core::dialog_kind kind);

/// One file-dialog import kind: how a picked file resolves to a destination,
/// and which data its finished job belongs to.
struct import_kind_entry {
    core::dialog_kind kind;

    bool (import_flow::*resolve_target)(import_job &, std::string_view,
                                        import_target_spec &) const;

    bool (import_flow::*resolve_owner)(import_job &, import_owner &) const;
};

struct import_flow {
    core::game *owner;

    void show_import_error(std::string_view reason) const {
        const std::string title(
            engine::i18n::tr(engine::i18n::key::errImportFailed));

        const std::string message(engine::i18n::tr(
            reason.empty() ? engine::i18n::key::errImportFailed : reason));

        owner->show_error(title, message);
    }

    static std::string import_target(const std::string &directory,
                                     std::string_view name,
                                     const file_name_parts &parts) {
        if (!name.empty()) {
            return engine::platform::file::join(
                {.directory = directory, .name = name});
        }

        return unique_file(directory, parts);
    }

    /// Resolves the sprite-expression owner: a job still matches only while its
    /// character and the expression modal are the ones it was queued for.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_sprite(import_job &job, import_owner &out) const {
        const core::character_editor_state &editor = owner->character_editor();

        if (job.owner_index != editor.character_index ||
            !editor.expression_modal_open) {
            return false;
        }

        out.character_data = owner->current_character();

        if (out.character_data == nullptr) {
            return false;
        }

        out.relative = nullptr;
        out.category = "characters";
        out.id = out.character_data->id;
        return true;
    }

    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_voice(import_job &job, import_owner &out) const {
        const core::character_editor_state &editor = owner->character_editor();

        if (job.owner_index != editor.character_index) {
            return false;
        }

        out.character_data = owner->current_character();

        if (out.character_data == nullptr) {
            return false;
        }

        out.relative = &out.character_data->voice;
        out.category = "characters";
        out.id = out.character_data->id;
        out.save_character = true;
        return true;
    }

    /// Resolves the preset-voice owner; a stale job has already written its
    /// file under the generated name, so it is removed rather than orphaned.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::exception when a file or directory operation fails.
    bool owner_for_preset_voice(import_job &job, import_owner &out) const {
        const core::character_editor_state &editor = owner->character_editor();
        out.character_data = owner->current_character();

        const std::optional<std::size_t> target =
            out.character_data == nullptr
                ? std::nullopt
                : preset_index_by_name(*out.character_data, job.preset_name);

        if (job.owner_index != editor.character_index ||
            !editor.presets_modal_open || !target.has_value()) {
            engine::platform::file::file_io::remove_quiet(job.target);
            return false;
        }

        job.slot_index = *target;
        out.preset_voice = true;
        return true;
    }

    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_thumbnail(import_job &job, import_owner &out) const {
        const core::map_editor_state &map_editor = owner->map_editor();

        if (job.owner_index != map_editor.map_index) {
            return false;
        }

        out.map_data = owner->current_map();

        if (out.map_data == nullptr ||
            job.owner_index >= owner->data()->maps().size()) {
            return false;
        }

        out.relative = &owner->data()->maps().at(job.owner_index).thumbnail;
        out.category = "maps";
        out.id = owner->data()->maps().at(job.owner_index).id;
        out.save_map = true;
        out.forget = true;
        return true;
    }

    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_scene_image(import_job &job, import_owner &out) const {
        const core::map_editor_state &map_editor = owner->map_editor();

        if (job.owner_index != map_editor.map_index ||
            job.slot_index != map_editor.scene_index) {
            return false;
        }

        out.map_data = owner->current_map();

        if (out.map_data == nullptr ||
            job.slot_index >= out.map_data->scenes.size()) {
            return false;
        }

        out.relative = &out.map_data->scenes.at(job.slot_index).image;
        out.category = "maps";
        out.id = out.map_data->id;
        out.save_map = true;
        return true;
    }

    /// Resolves the script-line owner: every index the job carries must still
    /// address a line of the script it was queued for.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_script_voice(import_job &job, import_owner &out) const {
        if (job.script_index >= owner->data()->scripts().size()) {
            return false;
        }

        out.script_data = &owner->data()->scripts().at(job.script_index);

        if (job.owner_index >= out.script_data->scenes.size() ||
            job.slot_index >=
                out.script_data->scenes.at(job.owner_index).lines.size()) {
            return false;
        }

        out.save_script = true;
        return true;
    }

    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_music(import_job &job, import_owner &out) const {
        const core::map_editor_state &map_editor = owner->map_editor();

        if (job.owner_index != map_editor.map_index) {
            return false;
        }

        out.map_data = owner->current_map();

        if (out.map_data == nullptr) {
            return false;
        }

        out.music = true;
        out.save_map = true;
        return true;
    }

    /// Writes the converted file's reference into the data it belongs to,
    /// choosing the field by what the job turned out to be.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    void apply_import_result(import_job &job, import_owner &out) const {
        if (out.preset_voice && out.character_data != nullptr) {
            const std::string voice_path = "characters/" +
                                           out.character_data->id +
                                           "/presets/" + file_name(job.target);

            out.character_data->presets.at(job.slot_index).voice = voice_path;

            owner->character_editor().presets_created_voices.push_back(
                voice_path);
        } else if (out.music) {
            data::music_track track;
            track.id = engine::platform::file::stem(job.target);
            track.name = job.label;

            track.rel =
                "maps/" + out.map_data->id + "/music/" + track.id + ".ogg";

            track.gain = job.gain;
            track.global = false;
            out.map_data->music_add(track);
        } else if (out.save_script && out.script_data != nullptr) {
            data::script_line &line =
                out.script_data->scenes.at(job.owner_index)
                    .lines.at(job.slot_index);

            line.voice =
                "scripts/" + out.script_data->id + "/voices/" +
                data::script_voice_name(job.owner_index, job.slot_index);

            line.voice_ready = true;
            line.spoken_text.clear();
        } else if (out.relative != nullptr) {
            *out.relative = relative_path(out.category, out.id, job.target);
        } else {
            const std::string text =
                relative_path(out.category, out.id, job.target);

            SDL_strlcpy(owner->character_editor().expression_sprite.data(),
                        text.c_str(),
                        owner->character_editor().expression_sprite.size());
        }
    }

    /// Persists only the data the applied reference belongs to, so an import
    /// never rewrites an unrelated library.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    void save_import_owner(import_job &job, const import_owner &out) const {
        if (out.save_script && out.script_data != nullptr) {
            std::ignore = owner->data()->script_save(*out.script_data);
        }

        if (out.save_character && out.character_data != nullptr) {
            std::ignore = owner->data()->character_save(*out.character_data);
        }

        if (out.save_map && out.map_data != nullptr) {
            std::ignore = owner->data()->map_save(*out.map_data);
        }

        if (out.forget) {
            owner->assets()->invalidate(job.target);
        }
    }

    /// Resolves the data a job belongs to, refusing one whose editor left the
    /// slot it was queued for; a refused job drops its converted file where the
    /// file was already written.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool resolve_import_owner(import_job &job, import_owner &out) {
        const import_kind_entry *entry = identify_target(job.kind);
        return entry != nullptr && (this->*entry->resolve_owner)(job, out);
    }

    void apply_import(import_job &job) {
        import_owner out;

        if (!resolve_import_owner(job, out)) {
            return;
        }

        if (!job.ok) {
            show_import_error(job.failure);
            return;
        }

        apply_import_result(job, out);
        save_import_owner(job, out);
    }

    bool target_for_sprite(import_job &job,
                           [[maybe_unused]] std::string_view path,
                           import_target_spec &spec) const {
        core::character_editor_state &editor = owner->character_editor();
        data::character *character_data = owner->current_character();

        if (character_data == nullptr || !editor.expression_modal_open) {
            return false;
        }

        editor.message.at(0) = '\0';
        spec.directory = owner->data()->character_dir(*character_data);
        job.owner_index = editor.character_index;
        spec.prefix = "sprite";
        return true;
    }

    bool target_for_voice(import_job &job,
                          [[maybe_unused]] std::string_view path,
                          import_target_spec &spec) const {
        core::character_editor_state &editor = owner->character_editor();
        data::character *character_data = owner->current_character();

        if (character_data == nullptr) {
            return false;
        }

        editor.message.at(0) = '\0';
        spec.directory = owner->data()->character_dir(*character_data);
        job.owner_index = editor.character_index;
        spec.name = "voice.ogg";
        return true;
    }

    bool target_for_preset_voice(import_job &job,
                                 [[maybe_unused]] std::string_view path,
                                 import_target_spec &spec) const {
        core::character_editor_state &editor = owner->character_editor();
        data::character *character_data = owner->current_character();

        if (character_data == nullptr || !editor.presets_modal_open ||
            !preset_index_by_name(*character_data,
                                  editor.preset_voice_target)) {
            return false;
        }

        editor.presets_message.at(0) = '\0';

        spec.directory = engine::platform::file::join({
            .directory = owner->data()->character_dir(*character_data),
            .name = "presets",
        });

        engine::platform::file::file_io::make_dir(spec.directory);
        job.owner_index = editor.character_index;
        job.preset_name = editor.preset_voice_target;
        spec.prefix = "preset";
        return true;
    }

    bool target_for_script_voice(import_job &job,
                                 [[maybe_unused]] std::string_view path,
                                 import_target_spec &spec) const {
        if (owner->script_view() == nullptr ||
            owner->script_editor().script_index >=
                owner->data()->scripts().size()) {
            return false;
        }

        const std::size_t script_index = owner->script_editor().script_index;

        data::script_document &script =
            owner->data()->scripts().at(script_index);

        const std::size_t scene_index = owner->script_view()->scene_index;
        const std::size_t line_index = owner->script_view()->line_index;

        if (scene_index >= script.scenes.size() ||
            line_index >= script.scenes.at(scene_index).lines.size()) {
            return false;
        }

        spec.directory = engine::platform::file::join(
            {.directory = owner->data()->script_dir(script), .name = "voices"});

        engine::platform::file::file_io::make_dir(spec.directory);
        spec.generated_name = data::script_voice_name(scene_index, line_index);
        spec.name = spec.generated_name;
        job.script_index = script_index;
        job.owner_index = scene_index;
        job.slot_index = line_index;
        return true;
    }

    bool target_for_thumbnail(import_job &job,
                              [[maybe_unused]] std::string_view path,
                              import_target_spec &spec) const {
        core::map_editor_state &map_editor = owner->map_editor();
        data::map *map_data = owner->current_map();

        if (map_data == nullptr) {
            return false;
        }

        map_editor.message.at(0) = '\0';
        spec.directory = owner->data()->map_dir(*map_data);
        job.owner_index = map_editor.map_index;
        spec.name = "thumbnail.webp";
        return true;
    }

    bool target_for_scene_image(import_job &job,
                                [[maybe_unused]] std::string_view path,
                                import_target_spec &spec) const {
        core::map_editor_state &map_editor = owner->map_editor();
        data::map *map_data = owner->current_map();

        if (map_data == nullptr || owner->current_scene() == nullptr) {
            return false;
        }

        map_editor.message.at(0) = '\0';
        spec.directory = owner->data()->map_dir(*map_data);
        job.owner_index = map_editor.map_index;
        job.slot_index = map_editor.scene_index;
        spec.prefix = "scene";
        return true;
    }

    bool target_for_music(import_job &job, std::string_view path,
                          import_target_spec &spec) const {
        core::map_editor_state &map_editor = owner->map_editor();
        data::map *map_data = owner->current_map();

        if (map_data == nullptr) {
            return false;
        }

        map_editor.message.at(0) = '\0';

        spec.directory = engine::platform::file::join(
            {.directory = owner->data()->map_dir(*map_data), .name = "music"});

        engine::platform::file::file_io::make_dir(spec.directory);
        spec.generated_name = random_music_id() + ".ogg";
        spec.name = spec.generated_name;
        job.owner_index = map_editor.map_index;
        job.label = engine::platform::file::stem(std::string(path));
        return true;
    }

    bool apply_target(const import_kind_entry &entry, import_job &job,
                      std::string_view path, import_target_spec &spec) {
        return (this->*entry.resolve_target)(job, path, spec);
    }

    /// Resolves the destination of a picked file, refusing a kind this window
    /// does not import from a file dialog.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param kind Category discriminator selecting the handled case.
    /// @param path Game-form path using forward slashes.
    /// @param spec Borrowed import_target_spec supplied by the caller.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool resolve_import_target(import_job &job, core::dialog_kind kind,
                               std::string_view path,
                               import_target_spec &spec) {
        const import_kind_entry *entry = identify_target(kind);
        return entry != nullptr && apply_target(*entry, job, path, spec);
    }

    void start(core::dialog_kind kind, std::string_view path) {
        if (path.empty() || owner->import_job() != nullptr) {
            return;
        }

        auto job = std::make_unique<import_job>();
        job->kind = kind;
        job->source = std::string(path);

        import_target_spec spec;

        if (!resolve_import_target(*job, kind, path, spec)) {
            return;
        }

        const std::string_view extension =
            kind == core::dialog_kind::CharacterPresetVoice ? "ogg" : "webp";

        std::string target =
            import_target(spec.directory, spec.name,
                          {.prefix = spec.prefix, .extension = extension});

        if (target.empty()) {
            show_import_error(engine::i18n::key::errSaveFailed);
            return;
        }

        job->target = std::move(target);

        owner->import_phase() = 0.0F;
        import_job *raw = job.get();

        const bool submitted = owner->tasks()->submit(
            {.work = [raw] { raw->run_import_job(); }, .discard = [] {}});

        if (!submitted) {
            show_import_error(engine::i18n::key::errImportFailed);
            return;
        }

        owner->set_import_job(std::move(job));
    }

    void poll() {
        if (owner->import_job() == nullptr) {
            return;
        }

        if (!owner->import_job()->finished.load(std::memory_order_acquire)) {
            return;
        }

        owner->tasks()->poll();

        std::unique_ptr<import_job> job{owner->import_job()};
        owner->set_import_job(nullptr);
        apply_import(*job);
    }
};

/// Every kind imported from a file dialog, listed once so target resolution and
/// owner resolution can never drift apart.
constexpr std::array<import_kind_entry, 7> import_kinds{
    {
        {
            .kind = core::dialog_kind::CharacterSprite,
            .resolve_target = &import_flow::target_for_sprite,
            .resolve_owner = &import_flow::owner_for_sprite,
        },
        {
            .kind = core::dialog_kind::CharacterVoice,
            .resolve_target = &import_flow::target_for_voice,
            .resolve_owner = &import_flow::owner_for_voice,
        },
        {
            .kind = core::dialog_kind::CharacterPresetVoice,
            .resolve_target = &import_flow::target_for_preset_voice,
            .resolve_owner = &import_flow::owner_for_preset_voice,
        },
        {
            .kind = core::dialog_kind::ScriptVoice,
            .resolve_target = &import_flow::target_for_script_voice,
            .resolve_owner = &import_flow::owner_for_script_voice,
        },
        {
            .kind = core::dialog_kind::MapThumbnail,
            .resolve_target = &import_flow::target_for_thumbnail,
            .resolve_owner = &import_flow::owner_for_thumbnail,
        },
        {
            .kind = core::dialog_kind::SceneImage,
            .resolve_target = &import_flow::target_for_scene_image,
            .resolve_owner = &import_flow::owner_for_scene_image,
        },
        {
            .kind = core::dialog_kind::MapMusic,
            .resolve_target = &import_flow::target_for_music,
            .resolve_owner = &import_flow::owner_for_music,
        },
    },
};

const import_kind_entry *identify_target(core::dialog_kind kind) {
    // The ranges algorithm returns a class iterator here, so the
    // qualified-auto suggestion does not compile.
    // NOLINTNEXTLINE(readability-qualified-auto)
    const auto found =
        std::ranges::find(import_kinds, kind, &import_kind_entry::kind);

    return found == import_kinds.end() ? nullptr : &*found;
}
} // namespace
} // namespace manotete::game::editor

namespace manotete::game::core {
void game::start_import(dialog_kind kind, std::string_view path) {
    editor::import_flow{this}.start(kind, path);
}

void game::poll_import() { editor::import_flow{this}.poll(); }
} // namespace manotete::game::core
