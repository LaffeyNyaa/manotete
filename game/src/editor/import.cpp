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
#include "manotete/game/ui/error_report.h"

namespace manotete::game::editor {
namespace {
std::string file_name(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

void show_import_error(core::state &game, std::string_view reason) {
    const std::string title(
        engine::i18n::tr(engine::i18n::key::errImportFailed));

    const std::string message(engine::i18n::tr(
        reason.empty() ? engine::i18n::key::errImportFailed : reason));

    ui::show_error(game, title, message);
}

std::string import_target(const std::string &directory, std::string_view name,
                          const file_name_parts &parts) {
    if (!name.empty()) {
        return engine::platform::file::join(
            {.directory = directory, .name = name});
    }

    return unique_file(directory, parts);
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

/// Resolves the sprite-expression owner: a job still matches only while its
/// character and the expression modal are the ones it was queued for.
bool owner_for_sprite(core::state &game, import_job &job, import_owner &owner) {
    const core::character_editor_state &editor = game.character_editor;

    if (job.owner_index != editor.character_index ||
        !editor.expression_modal_open) {
        return false;
    }

    owner.character_data = current_character(game);

    if (owner.character_data == nullptr) {
        return false;
    }

    owner.relative = nullptr;
    owner.category = "characters";
    owner.id = owner.character_data->id;
    return true;
}

/// Resolves the character-voice owner.
bool owner_for_voice(core::state &game, import_job &job, import_owner &owner) {
    const core::character_editor_state &editor = game.character_editor;

    if (job.owner_index != editor.character_index) {
        return false;
    }

    owner.character_data = current_character(game);

    if (owner.character_data == nullptr) {
        return false;
    }

    owner.relative = &owner.character_data->voice;
    owner.category = "characters";
    owner.id = owner.character_data->id;
    owner.save_character = true;
    return true;
}

/// Resolves the preset-voice owner; a stale job has already written its file
/// under the generated name, so it is removed rather than orphaned.
bool owner_for_preset_voice(core::state &game, import_job &job,
                            import_owner &owner) {
    const core::character_editor_state &editor = game.character_editor;
    owner.character_data = current_character(game);

    const std::optional<std::size_t> target =
        owner.character_data == nullptr
            ? std::nullopt
            : preset_index_by_name(*owner.character_data, job.preset_name);

    if (job.owner_index != editor.character_index ||
        !editor.presets_modal_open || !target.has_value()) {
        engine::platform::file::remove_quiet(job.target);
        return false;
    }

    job.slot_index = *target;
    owner.preset_voice = true;
    return true;
}

/// Resolves the map-thumbnail owner.
bool owner_for_thumbnail(core::state &game, import_job &job,
                         import_owner &owner) {
    const core::map_editor_state &map_editor = game.map_editor;

    if (job.owner_index != map_editor.map_index) {
        return false;
    }

    owner.map_data = current_map(game);

    if (owner.map_data == nullptr ||
        job.owner_index >= game.data->maps().size()) {
        return false;
    }

    owner.relative = &game.data->maps().at(job.owner_index).thumbnail;
    owner.category = "maps";
    owner.id = game.data->maps().at(job.owner_index).id;
    owner.save_map = true;
    owner.forget = true;
    return true;
}

/// Resolves the scene-image owner.
bool owner_for_scene_image(core::state &game, import_job &job,
                           import_owner &owner) {
    const core::map_editor_state &map_editor = game.map_editor;

    if (job.owner_index != map_editor.map_index ||
        job.slot_index != map_editor.scene_index) {
        return false;
    }

    owner.map_data = current_map(game);

    if (owner.map_data == nullptr ||
        job.slot_index >= owner.map_data->scenes.size()) {
        return false;
    }

    owner.relative = &owner.map_data->scenes.at(job.slot_index).image;
    owner.category = "maps";
    owner.id = owner.map_data->id;
    owner.save_map = true;
    return true;
}

/// Resolves the script-line owner: every index the job carries must still
/// address a line of the script it was queued for.
bool owner_for_script_voice(core::state &game, import_job &job,
                            import_owner &owner) {
    if (job.script_index >= game.data->scripts().size()) {
        return false;
    }

    owner.script_data = &game.data->scripts().at(job.script_index);

    if (job.owner_index >= owner.script_data->scenes.size() ||
        job.slot_index >=
            owner.script_data->scenes.at(job.owner_index).lines.size()) {
        return false;
    }

    owner.save_script = true;
    return true;
}

/// Resolves the map-music owner.
bool owner_for_music(core::state &game, import_job &job, import_owner &owner) {
    const core::map_editor_state &map_editor = game.map_editor;

    if (job.owner_index != map_editor.map_index) {
        return false;
    }

    owner.map_data = current_map(game);

    if (owner.map_data == nullptr) {
        return false;
    }

    owner.music = true;
    owner.save_map = true;
    return true;
}

/// Writes the converted file's reference into the data it belongs to, choosing
/// the field by what the job turned out to be.
void apply_import_result(core::state &game, import_job &job,
                         import_owner &owner) {
    if (owner.preset_voice && owner.character_data != nullptr) {
        const std::string voice_path = "characters/" +
                                       owner.character_data->id + "/presets/" +
                                       file_name(job.target);

        owner.character_data->presets.at(job.slot_index).voice = voice_path;
        game.character_editor.presets_created_voices.push_back(voice_path);
    } else if (owner.music) {
        data::music_track track;
        track.id = engine::platform::file::stem(job.target);
        track.name = job.label;

        track.rel =
            "maps/" + owner.map_data->id + "/music/" + track.id + ".ogg";

        track.gain = job.gain;
        track.global = false;
        owner.map_data->music_add(track);
    } else if (owner.save_script && owner.script_data != nullptr) {
        data::script_line &line = owner.script_data->scenes.at(job.owner_index)
                                      .lines.at(job.slot_index);

        line.voice = "scripts/" + owner.script_data->id + "/voices/" +
                     data::script_voice_name(job.owner_index, job.slot_index);

        line.voice_ready = true;
        line.spoken_text.clear();
    } else if (owner.relative != nullptr) {
        *owner.relative = relative_path(owner.category, owner.id, job.target);
    } else {
        const std::string text =
            relative_path(owner.category, owner.id, job.target);

        SDL_strlcpy(game.character_editor.expression_sprite.data(),
                    text.c_str(),
                    game.character_editor.expression_sprite.size());
    }
}

/// Persists only the data the applied reference belongs to, so an import never
/// rewrites an unrelated library.
void save_import_owner(core::state &game, import_job &job,
                       const import_owner &owner) {
    if (owner.save_script && owner.script_data != nullptr) {
        std::ignore = game.data->script_save(*owner.script_data);
    }

    if (owner.save_character && owner.character_data != nullptr) {
        std::ignore = game.data->character_save(*owner.character_data);
    }

    if (owner.save_map && owner.map_data != nullptr) {
        std::ignore = game.data->map_save(*owner.map_data);
    }

    if (owner.forget) {
        game.assets->invalidate(job.target);
    }
}

bool resolve_import_owner(core::state &game, import_job &job,
                          import_owner &owner);

void apply_import(core::state &game, import_job &job) {
    import_owner owner;

    if (!resolve_import_owner(game, job, owner)) {
        return;
    }

    if (!job.ok) {
        show_import_error(game, job.failure);
        return;
    }

    apply_import_result(game, job, owner);

    save_import_owner(game, job, owner);
}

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

bool target_for_sprite(core::state &game, import_job &job,
                       [[maybe_unused]] std::string_view path,
                       import_target_spec &spec) {
    core::character_editor_state &editor = game.character_editor;
    data::character *character_data = current_character(game);

    if (character_data == nullptr || !editor.expression_modal_open) {
        return false;
    }

    editor.message.at(0) = '\0';
    spec.directory = game.data->character_dir(*character_data);
    job.owner_index = editor.character_index;
    spec.prefix = "sprite";
    return true;
}

bool target_for_voice(core::state &game, import_job &job,
                      [[maybe_unused]] std::string_view path,
                      import_target_spec &spec) {
    core::character_editor_state &editor = game.character_editor;
    data::character *character_data = current_character(game);

    if (character_data == nullptr) {
        return false;
    }

    editor.message.at(0) = '\0';
    spec.directory = game.data->character_dir(*character_data);
    job.owner_index = editor.character_index;
    spec.name = "voice.ogg";
    return true;
}

bool target_for_preset_voice(core::state &game, import_job &job,
                             [[maybe_unused]] std::string_view path,
                             import_target_spec &spec) {
    core::character_editor_state &editor = game.character_editor;
    data::character *character_data = current_character(game);

    if (character_data == nullptr || !editor.presets_modal_open ||
        !preset_index_by_name(*character_data, editor.preset_voice_target)) {
        return false;
    }

    editor.presets_message.at(0) = '\0';

    spec.directory = engine::platform::file::join({
        .directory = game.data->character_dir(*character_data),
        .name = "presets",
    });

    engine::platform::file::make_dir(spec.directory);
    job.owner_index = editor.character_index;
    job.preset_name = editor.preset_voice_target;
    spec.prefix = "preset";
    return true;
}

bool target_for_script_voice(core::state &game, import_job &job,
                             [[maybe_unused]] std::string_view path,
                             import_target_spec &spec) {
    if (game.script_view == nullptr ||
        game.script_editor.script_index >= game.data->scripts().size()) {
        return false;
    }

    const std::size_t script_index = game.script_editor.script_index;
    data::script_document &script = game.data->scripts().at(script_index);
    const std::size_t scene_index = game.script_view->scene_index;
    const std::size_t line_index = game.script_view->line_index;

    if (scene_index >= script.scenes.size() ||
        line_index >= script.scenes.at(scene_index).lines.size()) {
        return false;
    }

    spec.directory = engine::platform::file::join(
        {.directory = game.data->script_dir(script), .name = "voices"});

    engine::platform::file::make_dir(spec.directory);
    spec.generated_name = data::script_voice_name(scene_index, line_index);
    spec.name = spec.generated_name;
    job.script_index = script_index;
    job.owner_index = scene_index;
    job.slot_index = line_index;
    return true;
}

bool target_for_thumbnail(core::state &game, import_job &job,
                          [[maybe_unused]] std::string_view path,
                          import_target_spec &spec) {
    core::map_editor_state &map_editor = game.map_editor;
    data::map *map_data = current_map(game);

    if (map_data == nullptr) {
        return false;
    }

    map_editor.message.at(0) = '\0';
    spec.directory = game.data->map_dir(*map_data);
    job.owner_index = map_editor.map_index;
    spec.name = "thumbnail.webp";
    return true;
}

bool target_for_scene_image(core::state &game, import_job &job,
                            [[maybe_unused]] std::string_view path,
                            import_target_spec &spec) {
    core::map_editor_state &map_editor = game.map_editor;
    data::map *map_data = current_map(game);

    if (map_data == nullptr || current_scene(game) == nullptr) {
        return false;
    }

    map_editor.message.at(0) = '\0';
    spec.directory = game.data->map_dir(*map_data);
    job.owner_index = map_editor.map_index;
    job.slot_index = map_editor.scene_index;
    spec.prefix = "scene";
    return true;
}

bool target_for_music(core::state &game, import_job &job, std::string_view path,
                      import_target_spec &spec) {
    core::map_editor_state &map_editor = game.map_editor;
    data::map *map_data = current_map(game);

    if (map_data == nullptr) {
        return false;
    }

    map_editor.message.at(0) = '\0';

    spec.directory = engine::platform::file::join(
        {.directory = game.data->map_dir(*map_data), .name = "music"});

    engine::platform::file::make_dir(spec.directory);
    spec.generated_name = random_music_id() + ".ogg";
    spec.name = spec.generated_name;
    job.owner_index = map_editor.map_index;
    job.label = engine::platform::file::stem(std::string(path));
    return true;
}

/// One file-dialog import kind: how a picked file resolves to a destination,
/// and which data its finished job belongs to.
struct import_kind_entry {
    core::dialog_kind kind;

    bool (*resolve_target)(core::state &, import_job &, std::string_view,
                           import_target_spec &);

    bool (*resolve_owner)(core::state &, import_job &, import_owner &);
};

/// Every kind imported from a file dialog, listed once so target resolution and
/// owner resolution can never drift apart.
constexpr std::array<import_kind_entry, 7> import_kinds{
    {
        {
            .kind = core::dialog_kind::CharacterSprite,
            .resolve_target = target_for_sprite,
            .resolve_owner = owner_for_sprite,
        },
        {
            .kind = core::dialog_kind::CharacterVoice,
            .resolve_target = target_for_voice,
            .resolve_owner = owner_for_voice,
        },
        {
            .kind = core::dialog_kind::CharacterPresetVoice,
            .resolve_target = target_for_preset_voice,
            .resolve_owner = owner_for_preset_voice,
        },
        {
            .kind = core::dialog_kind::ScriptVoice,
            .resolve_target = target_for_script_voice,
            .resolve_owner = owner_for_script_voice,
        },
        {
            .kind = core::dialog_kind::MapThumbnail,
            .resolve_target = target_for_thumbnail,
            .resolve_owner = owner_for_thumbnail,
        },
        {
            .kind = core::dialog_kind::SceneImage,
            .resolve_target = target_for_scene_image,
            .resolve_owner = owner_for_scene_image,
        },
        {
            .kind = core::dialog_kind::MapMusic,
            .resolve_target = target_for_music,
            .resolve_owner = owner_for_music,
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

bool apply_target(const import_kind_entry &entry, core::state &game,
                  import_job &job, std::string_view path,
                  import_target_spec &spec) {
    return entry.resolve_target(game, job, path, spec);
}

/// Resolves the data a job belongs to, refusing one whose editor left the slot
/// it was queued for; a refused job drops its converted file where the file was
/// already written.
bool resolve_import_owner(core::state &game, import_job &job,
                          import_owner &owner) {
    const import_kind_entry *entry = identify_target(job.kind);
    return entry != nullptr && entry->resolve_owner(game, job, owner);
}

/// Resolves the destination of a picked file, refusing a kind this window does
/// not import from a file dialog.
bool resolve_import_target(core::state &game, import_job &job,
                           core::dialog_kind kind, std::string_view path,
                           import_target_spec &spec) {
    const import_kind_entry *entry = identify_target(kind);
    return entry != nullptr && apply_target(*entry, game, job, path, spec);
}
} // namespace

void start_import(core::state &game, core::dialog_kind kind,
                  std::string_view path) {
    if (path.empty() || game.import_job != nullptr) {
        return;
    }

    auto job = std::make_unique<import_job>();
    job->kind = kind;
    job->source = std::string(path);

    import_target_spec spec;

    if (!resolve_import_target(game, *job, kind, path, spec)) {
        return;
    }

    const std::string_view extension =
        kind == core::dialog_kind::CharacterPresetVoice ? "ogg" : "webp";

    std::string target =
        import_target(spec.directory, spec.name,
                      {.prefix = spec.prefix, .extension = extension});

    if (target.empty()) {
        show_import_error(game, engine::i18n::key::errSaveFailed);
        return;
    }

    job->target = std::move(target);

    game.import_phase = 0.0F;
    import_job *raw = job.get();

    const bool submitted = game.tasks->submit(
        {.work = [raw] { run_import_job(*raw); }, .discard = [] {}});

    if (!submitted) {
        show_import_error(game, engine::i18n::key::errImportFailed);
        return;
    }

    game.import_job = std::move(job);
}

void poll_import(core::state &game) {
    if (game.import_job == nullptr) {
        return;
    }

    if (!game.import_job->finished.load(std::memory_order_acquire)) {
        return;
    }

    game.tasks->poll();

    std::unique_ptr<import_job> job = std::move(game.import_job);
    game.import_job.reset();
    apply_import(game, *job);
}
} // namespace manotete::game::editor
