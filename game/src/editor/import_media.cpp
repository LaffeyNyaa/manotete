#include <atomic>
#include <cstddef>
#include <exception>
#include <format>
#include <optional>
#include <random>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_format.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/engine/media/image.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/editor/import_internal.h"

namespace manotete::game::editor {
namespace {
constexpr int import_sprite_edge = 1920;
constexpr int import_thumbnail_edge = 640;
constexpr double import_min_seconds = 5.0;
constexpr double import_max_seconds = 60.0;
constexpr int import_min_rate = 16000;
constexpr float import_quality = 90.0F;

struct voice_rules {
    bool check_size = false;
    bool check_duration = false;
    bool check_rate = false;
};

struct import_media_io {
    static bool commit_import(const std::string &staged,
                              const std::string &target) {
        if (engine::platform::file::file_io::rename(
                {.source = staged, .destination = target})) {
            return true;
        }

        engine::platform::file::file_io::remove(staged);
        return false;
    }

    static void import_image(import_job &job) {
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

        const std::string staged =
            engine::platform::file::file_io::temp_path(job.target);

        if (!image->save_webp(staged, import_quality) ||
            !commit_import(staged, job.target)) {
            engine::platform::file::file_io::remove(staged);
            job.failure = engine::i18n::key::errSaveFailed;
            return;
        }

        job.ok = true;
    }

    static void encode_voice_job(import_job &job, engine::media::clip &clip,
                                 const voice_rules &rules) {
        const int sample_rate = clip.sample_rate;

        const double duration = static_cast<double>(clip.frame_count()) /
                                static_cast<double>(sample_rate);

        engine::media::normalize_voice_clip(clip.samples.data(),
                                            clip.samples.size());

        const std::string staged =
            engine::platform::file::file_io::temp_path(job.target);

        try {
            engine::media::audio::encode_ogg_mono(
                staged,
                {.samples = clip.samples, .sample_rate = clip.sample_rate}, 1U);
        } catch (const std::exception &) {
            engine::platform::file::file_io::remove(staged);
            job.failure = engine::i18n::key::errSaveFailed;
            return;
        }

        const std::optional<std::size_t> size =
            engine::platform::file::file_io::size(staged);

        std::string_view reason;

        if (!size.has_value() || *size == 0U) {
            reason = engine::i18n::key::errSaveFailed;
        } else if (rules.check_size && *size > max_voice_bytes) {
            reason = engine::i18n::key::errVoiceTooLarge;
        } else if (rules.check_duration && duration < import_min_seconds) {
            reason = engine::i18n::key::errVoiceTooShort;
        } else if (rules.check_duration && duration > import_max_seconds) {
            reason = engine::i18n::key::errVoiceTooLong;
        } else if (rules.check_rate && sample_rate < import_min_rate) {
            reason = engine::i18n::key::errSampleRateLow;
        }

        if (!reason.empty()) {
            engine::platform::file::file_io::remove(staged);
            job.failure = reason;
            return;
        }

        if (!commit_import(staged, job.target)) {
            job.failure = engine::i18n::key::errSaveFailed;
            return;
        }

        job.ok = true;
    }

    static bool decode_voice_source(const import_job &job,
                                    engine::media::clip &clip) {
        try {
            clip = engine::media::decode(job.source);
        } catch (const std::exception &) {
            return false;
        }

        return !clip.samples.empty() && clip.sample_rate > 0;
    }

    static void import_voice(import_job &job) {
        engine::media::clip clip;

        if (!decode_voice_source(job, clip)) {
            job.failure = engine::i18n::key::errVoiceUnreadable;
            return;
        }

        encode_voice_job(
            job, clip,
            {.check_size = true, .check_duration = true, .check_rate = true});
    }

    static void import_voice_custom(import_job &job) {
        const bool preset_voice =
            job.kind == core::dialog_kind::CharacterPresetVoice;

        engine::media::clip clip;

        if (!decode_voice_source(job, clip)) {
            job.failure = engine::i18n::key::errVoiceUnreadable;
            return;
        }

        if (preset_voice && clip.sample_rate < import_min_rate) {
            job.failure = engine::i18n::key::errSampleRateLow;
            return;
        }

        encode_voice_job(job, clip, {.check_size = preset_voice});
    }

    static void import_music(import_job &job) {
        const engine::media::audio_format format =
            engine::media::audio_format_probe::detect(job.source);

        if (format != engine::media::audio_format::Ogg &&
            format != engine::media::audio_format::Mp3) {
            job.failure = engine::i18n::key::errMusicSpec;
            return;
        }

        const std::optional<std::size_t> size =
            engine::platform::file::file_io::size(job.source);

        if (!size.has_value() || *size == 0U) {
            job.failure = engine::i18n::key::errMusicSpec;
            return;
        }

        const std::string staged =
            engine::platform::file::file_io::temp_path(job.target);

        engine::media::stereo_clip clip;

        try {
            clip =
                engine::media::audio_detail::audio_codec::decode_music_stereo(
                    job.source, 0);
        } catch (const std::exception &) {
            job.failure = engine::i18n::key::errMusicSpec;
            return;
        }

        if (clip.samples.empty() || clip.sample_rate <= 0) {
            job.failure = engine::i18n::key::errMusicSpec;
            return;
        }

        engine::media::normalize_voice_clip(clip.samples.data(),
                                            clip.samples.size());

        try {
            engine::media::audio::encode_ogg(staged, clip, 1U);
        } catch (const std::exception &) {
            engine::platform::file::file_io::remove(staged);
            job.failure = engine::i18n::key::errSaveFailed;
            return;
        }

        job.gain = 1.0F;

        if (!commit_import(staged, job.target)) {
            job.failure = engine::i18n::key::errSaveFailed;
            return;
        }

        job.ok = true;
    }
};
} // namespace

std::string random_music_id() {
    std::random_device device;
    std::string id;
    id.reserve(16);

    for (int byte = 0; byte < 8; ++byte) {
        id += std::format("{:02x}", device() & 0xFFU);
    }

    return id;
}

void import_job::run_import_job() {
    try {
        if (kind == core::dialog_kind::CharacterVoice) {
            import_media_io::import_voice(*this);
        } else if (kind == core::dialog_kind::ScriptVoice ||
                   kind == core::dialog_kind::CharacterPresetVoice) {
            import_media_io::import_voice_custom(*this);
        } else if (kind == core::dialog_kind::MapMusic) {
            import_media_io::import_music(*this);
        } else {
            import_media_io::import_image(*this);
        }
    } catch (const std::exception &) {
        ok = false;
        failure = engine::i18n::key::errImportFailed;
    }

    finished.store(true, std::memory_order_release);
}
} // namespace manotete::game::editor
