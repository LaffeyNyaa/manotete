#include "manotete/game/editor/import_flow.h"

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
#include "manotete/game/editor/import_internal_types.h"

namespace manotete::game::editor::detail {
namespace {
std::string file_name(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}
} // namespace

import_flow::import_flow(core::game *owner) : owner_(owner) {}

void import_flow::show_import_error(std::string_view reason) const {
    const std::string title(
        engine::i18n::tr(engine::i18n::key::errImportFailed));

    const std::string message(engine::i18n::tr(
        reason.empty() ? engine::i18n::key::errImportFailed : reason));

    owner_->show_error(title, message);
}

std::string import_flow::import_target(const std::string &directory,
                                       std::string_view name,
                                       const file_name_parts &parts) {
    if (!name.empty()) {
        return engine::platform::file::join(
            {.directory = directory, .name = name});
    }

    return unique_file(directory, parts);
}

/// Every kind imported from a file dialog, listed once so target resolution and
/// owner resolution can never drift apart.
const import_kind_entry *import_flow::entry_for(core::dialog_kind kind) {
    static constexpr std::array<import_kind_entry, 7> import_kinds{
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

    // The ranges algorithm returns a class iterator here, so the
    // qualified-auto suggestion does not compile.
    // NOLINTNEXTLINE(readability-qualified-auto)
    const auto found =
        std::ranges::find(import_kinds, kind, &import_kind_entry::kind);

    return found == import_kinds.end() ? nullptr : &*found;
}

bool import_flow::owner_for_sprite(import_job &job, import_owner &out) const {
    const core::character_editor_state &editor = owner_->character_editor();

    if (job.owner_index != editor.character_index ||
        !editor.expression_modal_open) {
        return false;
    }

    out.character_data = owner_->current_character();

    if (out.character_data == nullptr) {
        return false;
    }

    out.relative = nullptr;
    out.category = "characters";
    out.id = out.character_data->id;
    return true;
}

bool import_flow::owner_for_voice(import_job &job, import_owner &out) const {
    const core::character_editor_state &editor = owner_->character_editor();

    if (job.owner_index != editor.character_index) {
        return false;
    }

    out.character_data = owner_->current_character();

    if (out.character_data == nullptr) {
        return false;
    }

    out.relative = &out.character_data->voice;
    out.category = "characters";
    out.id = out.character_data->id;
    out.save_character = true;
    return true;
}

bool import_flow::owner_for_preset_voice(import_job &job,
                                         import_owner &out) const {
    const core::character_editor_state &editor = owner_->character_editor();
    out.character_data = owner_->current_character();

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

bool import_flow::owner_for_thumbnail(import_job &job,
                                      import_owner &out) const {
    const core::map_editor_state &map_editor = owner_->map_editor();

    if (job.owner_index != map_editor.map_index) {
        return false;
    }

    out.map_data = owner_->current_map();

    if (out.map_data == nullptr ||
        job.owner_index >= owner_->data()->maps().size()) {
        return false;
    }

    out.relative = &owner_->data()->maps().at(job.owner_index).thumbnail;
    out.category = "maps";
    out.id = owner_->data()->maps().at(job.owner_index).id;
    out.save_map = true;
    out.forget = true;
    return true;
}

bool import_flow::owner_for_scene_image(import_job &job,
                                        import_owner &out) const {
    const core::map_editor_state &map_editor = owner_->map_editor();

    if (job.owner_index != map_editor.map_index ||
        job.slot_index != map_editor.scene_index) {
        return false;
    }

    out.map_data = owner_->current_map();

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

bool import_flow::owner_for_script_voice(import_job &job,
                                         import_owner &out) const {
    if (job.script_index >= owner_->data()->scripts().size()) {
        return false;
    }

    out.script_data = &owner_->data()->scripts().at(job.script_index);

    if (job.owner_index >= out.script_data->scenes.size() ||
        job.slot_index >=
            out.script_data->scenes.at(job.owner_index).lines.size()) {
        return false;
    }

    out.save_script = true;
    return true;
}

bool import_flow::owner_for_music(import_job &job, import_owner &out) const {
    const core::map_editor_state &map_editor = owner_->map_editor();

    if (job.owner_index != map_editor.map_index) {
        return false;
    }

    out.map_data = owner_->current_map();

    if (out.map_data == nullptr) {
        return false;
    }

    out.music = true;
    out.save_map = true;
    return true;
}

void import_flow::apply_import_result(import_job &job,
                                      import_owner &out) const {
    if (out.preset_voice && out.character_data != nullptr) {
        const std::string voice_path = "characters/" + out.character_data->id +
                                       "/presets/" + file_name(job.target);

        out.character_data->presets.at(job.slot_index).voice = voice_path;

        owner_->character_editor().presets_created_voices.push_back(voice_path);
    } else if (out.music) {
        data::music_track track;
        track.id = engine::platform::file::stem(job.target);
        track.name = job.label;

        track.rel = "maps/" + out.map_data->id + "/music/" + track.id + ".ogg";

        track.gain = job.gain;
        track.global = false;
        out.map_data->music_add(track);
    } else if (out.save_script && out.script_data != nullptr) {
        data::script_line &line = out.script_data->scenes.at(job.owner_index)
                                      .lines.at(job.slot_index);

        line.voice = "scripts/" + out.script_data->id + "/voices/" +
                     data::script_voice_name(job.owner_index, job.slot_index);

        line.voice_ready = true;
        line.spoken_text.clear();
    } else if (out.relative != nullptr) {
        *out.relative = relative_path(out.category, out.id, job.target);
    } else {
        const std::string text =
            relative_path(out.category, out.id, job.target);

        SDL_strlcpy(owner_->character_editor().expression_sprite.data(),
                    text.c_str(),
                    owner_->character_editor().expression_sprite.size());
    }
}

void import_flow::save_import_owner(import_job &job,
                                    const import_owner &out) const {
    if (out.save_script && out.script_data != nullptr) {
        std::ignore = owner_->data()->script_save(*out.script_data);
    }

    if (out.save_character && out.character_data != nullptr) {
        std::ignore = owner_->data()->character_save(*out.character_data);
    }

    if (out.save_map && out.map_data != nullptr) {
        std::ignore = owner_->data()->map_save(*out.map_data);
    }

    if (out.forget) {
        owner_->assets()->invalidate(job.target);
    }
}

bool import_flow::resolve_import_owner(import_job &job, import_owner &out) {
    const import_kind_entry *entry = entry_for(job.kind);
    return entry != nullptr && (this->*entry->resolve_owner)(job, out);
}

void import_flow::apply_import(import_job &job) {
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

bool import_flow::target_for_sprite(import_job &job,
                                    [[maybe_unused]] std::string_view path,
                                    import_target_spec &spec) const {
    core::character_editor_state &editor = owner_->character_editor();
    data::character *character_data = owner_->current_character();

    if (character_data == nullptr || !editor.expression_modal_open) {
        return false;
    }

    editor.message.at(0) = '\0';
    spec.directory = owner_->data()->character_dir(*character_data);
    job.owner_index = editor.character_index;
    spec.prefix = "sprite";
    return true;
}

bool import_flow::target_for_voice(import_job &job,
                                   [[maybe_unused]] std::string_view path,
                                   import_target_spec &spec) const {
    core::character_editor_state &editor = owner_->character_editor();
    data::character *character_data = owner_->current_character();

    if (character_data == nullptr) {
        return false;
    }

    editor.message.at(0) = '\0';
    spec.directory = owner_->data()->character_dir(*character_data);
    job.owner_index = editor.character_index;
    spec.name = "voice.ogg";
    return true;
}

bool import_flow::target_for_preset_voice(
    import_job &job, [[maybe_unused]] std::string_view path,
    import_target_spec &spec) const {
    core::character_editor_state &editor = owner_->character_editor();
    data::character *character_data = owner_->current_character();

    if (character_data == nullptr || !editor.presets_modal_open ||
        !preset_index_by_name(*character_data, editor.preset_voice_target)) {
        return false;
    }

    editor.presets_message.at(0) = '\0';

    spec.directory = engine::platform::file::join({
        .directory = owner_->data()->character_dir(*character_data),
        .name = "presets",
    });

    engine::platform::file::file_io::make_dir(spec.directory);
    job.owner_index = editor.character_index;
    job.preset_name = editor.preset_voice_target;
    spec.prefix = "preset";
    return true;
}

bool import_flow::target_for_script_voice(
    import_job &job, [[maybe_unused]] std::string_view path,
    import_target_spec &spec) const {
    if (owner_->script_view() == nullptr ||
        owner_->script_editor().script_index >=
            owner_->data()->scripts().size()) {
        return false;
    }

    const std::size_t script_index = owner_->script_editor().script_index;

    data::script_document &script = owner_->data()->scripts().at(script_index);

    const std::size_t scene_index = owner_->script_view()->scene_index;
    const std::size_t line_index = owner_->script_view()->line_index;

    if (scene_index >= script.scenes.size() ||
        line_index >= script.scenes.at(scene_index).lines.size()) {
        return false;
    }

    spec.directory = engine::platform::file::join(
        {.directory = owner_->data()->script_dir(script), .name = "voices"});

    engine::platform::file::file_io::make_dir(spec.directory);
    spec.generated_name = data::script_voice_name(scene_index, line_index);
    spec.name = spec.generated_name;
    job.script_index = script_index;
    job.owner_index = scene_index;
    job.slot_index = line_index;
    return true;
}

bool import_flow::target_for_thumbnail(import_job &job,
                                       [[maybe_unused]] std::string_view path,
                                       import_target_spec &spec) const {
    core::map_editor_state &map_editor = owner_->map_editor();
    data::map *map_data = owner_->current_map();

    if (map_data == nullptr) {
        return false;
    }

    map_editor.message.at(0) = '\0';
    spec.directory = owner_->data()->map_dir(*map_data);
    job.owner_index = map_editor.map_index;
    spec.name = "thumbnail.webp";
    return true;
}

bool import_flow::target_for_scene_image(import_job &job,
                                         [[maybe_unused]] std::string_view path,
                                         import_target_spec &spec) const {
    core::map_editor_state &map_editor = owner_->map_editor();
    data::map *map_data = owner_->current_map();

    if (map_data == nullptr || owner_->current_scene() == nullptr) {
        return false;
    }

    map_editor.message.at(0) = '\0';
    spec.directory = owner_->data()->map_dir(*map_data);
    job.owner_index = map_editor.map_index;
    job.slot_index = map_editor.scene_index;
    spec.prefix = "scene";
    return true;
}

bool import_flow::target_for_music(import_job &job, std::string_view path,
                                   import_target_spec &spec) const {
    core::map_editor_state &map_editor = owner_->map_editor();
    data::map *map_data = owner_->current_map();

    if (map_data == nullptr) {
        return false;
    }

    map_editor.message.at(0) = '\0';

    spec.directory = engine::platform::file::join(
        {.directory = owner_->data()->map_dir(*map_data), .name = "music"});

    engine::platform::file::file_io::make_dir(spec.directory);
    spec.generated_name = random_music_id() + ".ogg";
    spec.name = spec.generated_name;
    job.owner_index = map_editor.map_index;
    job.label = engine::platform::file::stem(std::string(path));
    return true;
}

bool import_flow::apply_target(const import_kind_entry &entry, import_job &job,
                               std::string_view path,
                               import_target_spec &spec) {
    return (this->*entry.resolve_target)(job, path, spec);
}

bool import_flow::resolve_import_target(import_job &job, core::dialog_kind kind,
                                        std::string_view path,
                                        import_target_spec &spec) {
    const import_kind_entry *entry = entry_for(kind);
    return entry != nullptr && apply_target(*entry, job, path, spec);
}

void import_flow::start(core::dialog_kind kind, std::string_view path) {
    if (path.empty() || owner_->import_job() != nullptr) {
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

    owner_->import_phase() = 0.0F;
    import_job *raw = job.get();

    const bool submitted = owner_->tasks()->submit(
        {.work = [raw] { raw->run_import_job(); }, .discard = [] {}});

    if (!submitted) {
        show_import_error(engine::i18n::key::errImportFailed);
        return;
    }

    owner_->set_import_job(std::move(job));
}

void import_flow::poll() {
    if (owner_->import_job() == nullptr) {
        return;
    }

    if (!owner_->import_job()->finished.load(std::memory_order_acquire)) {
        return;
    }

    owner_->tasks()->poll();

    std::unique_ptr<import_job> job = owner_->take_import_job();
    apply_import(*job);
}
} // namespace manotete::game::editor::detail
