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

/// Swaps a converted temporary file in as `target`, so a rejected conversion
/// never truncates or deletes the file it would have replaced.
bool commit_import(const std::string &staged, const std::string &target) {
    if (engine::platform::file::rename(
            {.source = staged, .destination = target})) {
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
        written = engine::platform::file::copy(
            {.source = job.source, .destination = staged});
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

/// Converts a supported voice file to the line's mp3 at any length, normalized
/// to the shared reference loudness so it matches a synthesized voice. A
/// preset voice additionally follows the character sample's size and rate
/// rules, while a script line keeps the unrestricted custom import.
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
                clip.samples.at(index) =
                    (stereo.samples.at(index * 2U) +
                     stereo.samples.at((index * 2U) + 1U)) *
                    0.5F;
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

        if (!engine::platform::file::copy(
                {.source = job.source, .destination = staged})) {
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
        engine::media::encode_ogg(staged, clip, 1U);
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

void run_import_job(import_job &job) {
    try {
        if (job.kind == core::dialog_kind::CharacterVoice) {
            import_voice(job);
        } else if (job.kind == core::dialog_kind::ScriptVoice ||
                   job.kind == core::dialog_kind::CharacterPresetVoice) {
            import_voice_custom(job);
        } else if (job.kind == core::dialog_kind::MapMusic) {
            import_music(job);
        } else {
            import_image(job);
        }
    } catch (const std::exception &) {
        job.ok = false;
        job.failure = engine::i18n::key::errImportFailed;
    }

    job.finished.store(true, std::memory_order_release);
}
} // namespace manotete::game::editor
