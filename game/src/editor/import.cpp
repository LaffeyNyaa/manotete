#include <cstdint>
#include <exception>
#include <format>
#include <memory>
#include <optional>
#include <random>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_format.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/engine/media/image.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/data/script.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/error_report.h"

namespace manotete::game::editor {

namespace {

constexpr int import_sprite_edge = 1920;
constexpr int import_thumbnail_edge = 640;
constexpr double import_min_seconds = 5.0;
constexpr double import_max_seconds = 60.0;
constexpr int import_min_rate = 16000;
constexpr float import_quality = 90.0f;

std::string file_name(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");

    return slash == std::string::npos ? path : path.substr(slash + 1);
}

/** Short random id used as the stored stem of an imported music file. */
std::string random_music_id() {
    std::random_device device;
    std::string id;
    id.reserve(16);

    for (int byte = 0; byte < 8; ++byte) {
        id += std::format("{:02x}", device() & 0xFFU);
    }

    return id;
}

void show_import_error(core::state &game, std::string_view reason) {
    const std::string title(
        engine::i18n::tr(engine::i18n::key::errImportFailed));

    const std::string message(engine::i18n::tr(
        reason.empty() ? engine::i18n::key::errImportFailed : reason));

    ui::show_error(game, title, message);
}

/** Swaps a converted temporary file in as `target`, so a rejected conversion
    never truncates or deletes the file it would have replaced. */
bool commit_import(const std::string &staged, const std::string &target) {
    if (engine::platform::file::rename(staged, target)) {
        return true;
    }

    engine::platform::file::remove(staged);
    return false;
}

void import_image(import_job &job) {
    std::optional<engine::media::image> image =
        engine::media::image::load(job.source);

    if (!image.has_value()) {
        job.failure = engine::i18n::key::errImportFailed;
        return;
    }

    if (job.kind == core::dialog_kind::MapThumbnail) {
        if (image->width != image->height ||
            image->width > import_thumbnail_edge) {
            image->scale_to_square(import_thumbnail_edge);
        }
    } else {
        image->scale_to_fit(import_sprite_edge);
    }

    const std::string staged = engine::platform::file::temp_path(job.target);

    if (!image->save_webp(staged, import_quality) ||
        !commit_import(staged, job.target)) {
        engine::platform::file::remove(staged);
        job.failure = engine::i18n::key::errSaveFailed;
        return;
    }

    job.ok = true;
}

void import_voice(import_job &job) {
    engine::media::clip clip;

    try {
        clip = engine::media::decode(job.source);
    } catch (const std::exception &) {
        job.failure = engine::i18n::key::errVoiceUnreadable;
        return;
    }

    if (clip.samples.empty() || clip.sample_rate <= 0) {
        job.failure = engine::i18n::key::errVoiceUnreadable;
        return;
    }

    const int sample_rate = clip.sample_rate;

    const double duration = static_cast<double>(clip.frame_count()) /
                            static_cast<double>(sample_rate);

    const std::string staged = engine::platform::file::temp_path(job.target);
    bool written = false;

    const bool source_mp3 = engine::media::detect_audio_format(job.source) ==
                            engine::media::audio_format::Mp3;

    if (source_mp3) {
        written = engine::platform::file::copy(job.source, staged);
    } else {
        try {
            engine::media::encode_mp3(staged, clip.samples.data(),
                                      clip.samples.size(), clip.sample_rate);

            written = true;
        } catch (const std::exception &) {
            written = false;
        }
    }

    if (!written) {
        engine::platform::file::remove(staged);
        job.failure = engine::i18n::key::errSaveFailed;
        return;
    }

    const std::optional<std::size_t> size =
        engine::platform::file::size(staged);

    std::string_view reason;

    if (!size.has_value() || *size == 0U) {
        reason = engine::i18n::key::errSaveFailed;
    } else if (*size > max_voice_bytes) {
        reason = engine::i18n::key::errVoiceTooLarge;
    } else if (duration < import_min_seconds) {
        reason = engine::i18n::key::errVoiceTooShort;
    } else if (duration > import_max_seconds) {
        reason = engine::i18n::key::errVoiceTooLong;
    } else if (sample_rate < import_min_rate) {
        reason = engine::i18n::key::errSampleRateLow;
    }

    if (!reason.empty()) {
        engine::platform::file::remove(staged);
        job.failure = reason;
        return;
    }

    if (!commit_import(staged, job.target)) {
        job.failure = engine::i18n::key::errSaveFailed;
        return;
    }

    job.ok = true;
}

/** Converts a supported voice file to the line's mp3 at any length, normalized
    to the shared reference loudness so it matches a synthesized voice. A
    preset voice additionally follows the character sample's size and rate
    rules, while a script line keeps the unrestricted custom import. */
void import_voice_custom(import_job &job) {
    const bool preset_voice =
        job.kind == core::dialog_kind::CharacterPresetVoice;

    const bool source_ogg = engine::media::detect_audio_format(job.source) ==
                            engine::media::audio_format::Ogg;

    engine::media::clip clip;

    try {
        if (source_ogg) {
            const engine::media::stereo_clip stereo =
                engine::media::decode_ogg_stereo(job.source, 0);

            const std::size_t frames = stereo.frame_count();

            clip.sample_rate = stereo.sample_rate;
            clip.samples.resize(frames);

            for (std::size_t index = 0; index < frames; ++index) {
                clip.samples[index] = (stereo.samples[index * 2U] +
                                       stereo.samples[index * 2U + 1U]) *
                                      0.5f;
            }
        } else {
            clip = engine::media::decode(job.source);
        }
    } catch (const std::exception &) {
        job.failure = engine::i18n::key::errVoiceUnreadable;
        return;
    }

    if (clip.samples.empty() || clip.sample_rate <= 0) {
        job.failure = engine::i18n::key::errVoiceUnreadable;
        return;
    }

    if (preset_voice && clip.sample_rate < import_min_rate) {
        job.failure = engine::i18n::key::errSampleRateLow;
        return;
    }

    engine::media::normalize_voice_clip(clip.samples.data(),
                                        clip.samples.size());

    const std::string staged = engine::platform::file::temp_path(job.target);

    try {
        engine::media::encode_mp3(staged, clip.samples.data(),
                                  clip.samples.size(), clip.sample_rate);
    } catch (const std::exception &) {
        engine::platform::file::remove(staged);
        job.failure = engine::i18n::key::errSaveFailed;
        return;
    }

    const std::optional<std::size_t> size =
        engine::platform::file::size(staged);

    if (!size.has_value() || *size == 0U) {
        engine::platform::file::remove(staged);
        job.failure = engine::i18n::key::errSaveFailed;
        return;
    }

    if (preset_voice && *size > max_voice_bytes) {
        engine::platform::file::remove(staged);
        job.failure = engine::i18n::key::errVoiceTooLarge;
        return;
    }

    if (!commit_import(staged, job.target)) {
        job.failure = engine::i18n::key::errSaveFailed;
        return;
    }

    job.ok = true;
}

void import_music(import_job &job) {
    const engine::media::audio_format format =
        engine::media::detect_audio_format(job.source);

    const bool source_ogg = format == engine::media::audio_format::Ogg;
    const bool source_mp3 = format == engine::media::audio_format::Mp3;

    if (!source_ogg && !source_mp3) {
        job.failure = engine::i18n::key::errMusicSpec;
        return;
    }

    const std::optional<std::size_t> size =
        engine::platform::file::size(job.source);

    if (!size.has_value() || *size == 0U) {
        job.failure = engine::i18n::key::errMusicSpec;
        return;
    }

    const std::string staged = engine::platform::file::temp_path(job.target);

    if (source_ogg) {
        try {
            job.gain = engine::media::ogg_loudness_gain(job.source);
        } catch (const std::exception &) {
            job.failure = engine::i18n::key::errMusicSpec;
            return;
        }

        if (!engine::platform::file::copy(job.source, staged)) {
            engine::platform::file::remove(staged);
            job.failure = engine::i18n::key::errSaveFailed;
            return;
        }

        if (!commit_import(staged, job.target)) {
            job.failure = engine::i18n::key::errSaveFailed;
            return;
        }

        job.ok = true;
        return;
    }

    engine::media::stereo_clip clip;

    try {
        clip = engine::media::decode_mp3_stereo(job.source, 0);
    } catch (const std::exception &) {
        job.failure = engine::i18n::key::errMusicSpec;
        return;
    }

    try {
        engine::media::encode_ogg(staged, clip.samples.data(),
                                  clip.frame_count(), clip.sample_rate, 1U);
    } catch (const std::exception &) {
        engine::platform::file::remove(staged);
        job.failure = engine::i18n::key::errSaveFailed;
        return;
    }

    try {
        job.gain = engine::media::ogg_loudness_gain(staged);
    } catch (const std::exception &) {
        engine::platform::file::remove(staged);
        job.failure = engine::i18n::key::errMusicSpec;
        return;
    }

    if (!commit_import(staged, job.target)) {
        job.failure = engine::i18n::key::errSaveFailed;
        return;
    }

    job.ok = true;
}

std::string import_target(const std::string &directory, const char *name,
                          const char *prefix, const char *extension = "webp") {
    if (name != nullptr) {
        return engine::platform::file::join(directory, name);
    }

    return unique_file(directory.c_str(), prefix, extension);
}

void apply_import(core::state &game, import_job &job) {
    core::character_editor_state &editor = game.character_editor;
    core::map_editor_state &map_editor = game.map_editor;
    data::character *character_data = nullptr;
    data::map *map_data = nullptr;
    data::script_document *script_data = nullptr;
    std::string *relative = nullptr;
    const char *category = nullptr;
    const char *id = nullptr;
    bool save_character = false;
    bool save_map = false;
    bool save_script = false;
    bool forget = false;
    bool music = false;
    bool preset_voice = false;

    switch (job.kind) {
    case core::dialog_kind::CharacterSprite:
        if (job.owner_index != editor.character_index ||
            !editor.expression_modal_open) {
            return;
        }

        character_data = current_character(game);

        if (character_data == nullptr) {
            return;
        }

        relative = nullptr;
        category = "characters";
        id = character_data->id.c_str();
        break;
    case core::dialog_kind::CharacterVoice:
        if (job.owner_index != editor.character_index) {
            return;
        }

        character_data = current_character(game);

        if (character_data == nullptr) {
            return;
        }

        relative = &character_data->voice;
        category = "characters";
        id = character_data->id.c_str();
        save_character = true;
        break;

    case core::dialog_kind::CharacterPresetVoice: {
        character_data = current_character(game);

        const std::size_t target =
            character_data == nullptr
                ? SIZE_MAX
                : preset_index_by_name(*character_data, job.preset_name);

        if (job.owner_index != editor.character_index ||
            !editor.presets_modal_open || target == SIZE_MAX) {
            engine::platform::file::remove(job.target);
            return;
        }

        job.slot_index = target;
        preset_voice = true;
        break;
    }
    case core::dialog_kind::MapThumbnail:
        if (job.owner_index != map_editor.map_index) {
            return;
        }

        map_data = current_map(game);

        if (map_data == nullptr ||
            job.owner_index >= game.data->maps().size()) {
            return;
        }

        relative = &game.data->maps()[job.owner_index].thumbnail;
        category = "maps";
        id = game.data->maps()[job.owner_index].id.c_str();
        save_map = true;
        forget = true;
        break;
    case core::dialog_kind::SceneImage:
        if (job.owner_index != map_editor.map_index ||
            job.slot_index != map_editor.scene_index) {
            return;
        }

        map_data = current_map(game);

        if (map_data == nullptr || job.slot_index >= map_data->scenes.size()) {
            return;
        }

        relative = &map_data->scenes[job.slot_index].image;
        category = "maps";
        id = map_data->id.c_str();
        save_map = true;
        break;
    case core::dialog_kind::ScriptVoice:
        if (job.script_index >= game.data->scripts().size()) {
            return;
        }

        script_data = &game.data->scripts()[job.script_index];

        if (job.owner_index >= script_data->scenes.size() ||
            job.slot_index >=
                script_data->scenes[job.owner_index].lines.size()) {
            return;
        }

        save_script = true;
        break;
    case core::dialog_kind::MapMusic:
        if (job.owner_index != map_editor.map_index) {
            return;
        }

        map_data = current_map(game);

        if (map_data == nullptr) {
            return;
        }

        music = true;
        save_map = true;
        break;
    case core::dialog_kind::ScriptImport:
    case core::dialog_kind::ScriptExport:
    case core::dialog_kind::MapImport:
    case core::dialog_kind::MapExport:
    case core::dialog_kind::CharacterImport:
    case core::dialog_kind::CharacterExport:
    case core::dialog_kind::VideoExport:
    case core::dialog_kind::RecordingImport:
    case core::dialog_kind::RecordingExport:
    case core::dialog_kind::None:
        return;
    }

    if (!job.ok) {
        show_import_error(game, job.failure);
        return;
    }

    if (preset_voice && character_data != nullptr) {
        const std::string voice_path = "characters/" + character_data->id +
                                       "/presets/" + file_name(job.target);

        character_data->presets[job.slot_index].voice = voice_path;
        editor.presets_created_voices.push_back(voice_path);
    } else if (music) {
        data::music_track track;
        track.id = engine::platform::file::stem(job.target);
        track.name = job.label;
        track.rel = "maps/" + map_data->id + "/music/" + track.id + ".ogg";
        track.gain = job.gain;
        track.global = false;
        map_data->music_add(track);
    } else if (save_script && script_data != nullptr) {
        data::script_line &line =
            script_data->scenes[job.owner_index].lines[job.slot_index];

        line.voice = "scripts/" + script_data->id + "/voices/" +
                     data::script_voice_name(job.owner_index, job.slot_index);

        line.voice_ready = true;
        line.spoken_text.clear();
    } else if (relative != nullptr) {
        *relative = relative_path(category, id, job.target.c_str());
    } else {
        const std::string text =
            relative_path(category, id, job.target.c_str());

        SDL_strlcpy(editor.expression_sprite.data(), text.c_str(),
                    editor.expression_sprite.size());
    }

    if (save_script && script_data != nullptr) {
        game.data->script_save(*script_data);
    }

    if (save_character && character_data != nullptr) {
        game.data->character_save(*character_data);
    }

    if (save_map && map_data != nullptr) {
        game.data->map_save(*map_data);
    }

    if (forget) {
        game.assets->invalidate(job.target);
    }
}

} // namespace

void start_import(core::state &game, core::dialog_kind kind, const char *path) {
    if (path == nullptr || game.import_job != nullptr) {
        return;
    }

    core::character_editor_state &editor = game.character_editor;
    core::map_editor_state &map_editor = game.map_editor;
    data::character *character_data = nullptr;
    auto job = std::make_unique<import_job>();
    job->kind = kind;
    job->source = path;

    std::string directory;
    std::string generated_name;
    const char *name = nullptr;
    const char *prefix = nullptr;

    switch (kind) {
    case core::dialog_kind::CharacterSprite:
        character_data = current_character(game);

        if (character_data == nullptr || !editor.expression_modal_open) {
            return;
        }

        editor.message[0] = '\0';
        directory = game.data->character_dir(*character_data);
        job->owner_index = editor.character_index;
        prefix = "sprite";
        break;
    case core::dialog_kind::CharacterVoice:
        character_data = current_character(game);

        if (character_data == nullptr) {
            return;
        }

        editor.message[0] = '\0';
        directory = game.data->character_dir(*character_data);
        job->owner_index = editor.character_index;
        name = "voice.mp3";
        break;
    case core::dialog_kind::CharacterPresetVoice:
        character_data = current_character(game);

        if (character_data == nullptr || !editor.presets_modal_open ||
            preset_index_by_name(*character_data, editor.preset_voice_target) ==
                SIZE_MAX) {
            return;
        }

        editor.presets_message[0] = '\0';

        directory = engine::platform::file::join(
            game.data->character_dir(*character_data), "presets");

        engine::platform::file::make_dir(directory);
        job->owner_index = editor.character_index;
        job->preset_name = editor.preset_voice_target;
        prefix = "preset";
        break;

    case core::dialog_kind::ScriptVoice: {
        if (game.script_view == nullptr ||
            game.script_editor.script_index >= game.data->scripts().size()) {
            return;
        }

        const std::size_t script_index = game.script_editor.script_index;
        data::script_document &script = game.data->scripts()[script_index];
        const std::size_t scene_index = game.script_view->scene_index;
        const std::size_t line_index = game.script_view->line_index;

        if (scene_index >= script.scenes.size() ||
            line_index >= script.scenes[scene_index].lines.size()) {
            return;
        }

        directory = engine::platform::file::join(
            game.data->script_dir(script).c_str(), "voices");

        engine::platform::file::make_dir(directory);
        generated_name = data::script_voice_name(scene_index, line_index);
        name = generated_name.c_str();
        job->script_index = script_index;
        job->owner_index = scene_index;
        job->slot_index = line_index;
        break;
    }

    case core::dialog_kind::MapThumbnail: {
        data::map *map_data = current_map(game);

        if (map_data == nullptr) {
            return;
        }

        map_editor.message[0] = '\0';
        directory = game.data->map_dir(*map_data);
        job->owner_index = map_editor.map_index;
        name = "thumbnail.webp";
        break;
    }

    case core::dialog_kind::SceneImage: {
        data::map *map_data = current_map(game);

        if (map_data == nullptr || current_scene(game) == nullptr) {
            return;
        }

        map_editor.message[0] = '\0';
        directory = game.data->map_dir(*map_data);
        job->owner_index = map_editor.map_index;
        job->slot_index = map_editor.scene_index;
        prefix = "scene";
        break;
    }

    case core::dialog_kind::MapMusic: {
        data::map *map_data = current_map(game);

        if (map_data == nullptr) {
            return;
        }

        map_editor.message[0] = '\0';

        directory = engine::platform::file::join(
            game.data->map_dir(*map_data).c_str(), "music");

        engine::platform::file::make_dir(directory);
        generated_name = random_music_id() + ".ogg";
        name = generated_name.c_str();
        job->owner_index = map_editor.map_index;
        job->label = engine::platform::file::stem(path);
        break;
    }
    case core::dialog_kind::ScriptImport:
    case core::dialog_kind::ScriptExport:
    case core::dialog_kind::MapImport:
    case core::dialog_kind::MapExport:
    case core::dialog_kind::CharacterImport:
    case core::dialog_kind::CharacterExport:
    case core::dialog_kind::VideoExport:
    case core::dialog_kind::RecordingImport:
    case core::dialog_kind::RecordingExport:
    case core::dialog_kind::None:
        return;
    }

    const char *extension =
        kind == core::dialog_kind::CharacterPresetVoice ? "mp3" : "webp";

    std::string target = import_target(directory, name, prefix, extension);

    if (target.empty()) {
        show_import_error(game, engine::i18n::key::errSaveFailed);
        return;
    }

    job->target = std::move(target);

    game.import_phase = 0.0f;
    import_job *raw = job.get();

    const bool submitted = game.tasks->submit(
        [raw]() {
            try {
                if (raw->kind == core::dialog_kind::CharacterVoice) {
                    import_voice(*raw);
                } else if (raw->kind == core::dialog_kind::ScriptVoice ||
                           raw->kind ==
                               core::dialog_kind::CharacterPresetVoice) {
                    import_voice_custom(*raw);
                } else if (raw->kind == core::dialog_kind::MapMusic) {
                    import_music(*raw);
                } else {
                    import_image(*raw);
                }
            } catch (const std::exception &) {
                raw->ok = false;
                raw->failure = engine::i18n::key::errImportFailed;
            }

            raw->finished.store(true, std::memory_order_release);
        },

        []() {});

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
