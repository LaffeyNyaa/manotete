#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <thread>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <sys/types.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/video/android_muxer.h"
#include "manotete/engine/video/codec_input_layout.h"
#include "manotete/engine/video/platform_encoder.h"
#include "manotete/engine/video/video_bitrate.h"
#include "manotete/engine/video/yuv420.h"

namespace manotete::engine::video::video_detail {
namespace {
constexpr std::int64_t time_base = 1'000'000;

constexpr int audio_rate = 48'000;
constexpr int audio_channels = 2;

constexpr std::size_t audio_bytes_per_frame = 4;

/// The frame range one audio write still feeds: the total frame count and the
/// offset the next chunk starts at.
struct audio_chunk_range {
    std::size_t frames = 0;
    std::size_t offset = 0;
};

constexpr std::int32_t audio_bitrate = 128'000;
constexpr std::int32_t audio_max_input_size = 16'384;
constexpr std::int32_t aac_profile_lc = 2;

constexpr std::int32_t video_color_format_semi_planar = 0x15;
constexpr std::int32_t video_color_format_planar = 0x13;
constexpr std::int32_t video_color_format_flexible = 0x7F000789;

constexpr std::int64_t dequeue_timeout_us = 10'000;
constexpr std::int64_t input_deadline_ms = 2'000;
constexpr std::int64_t flush_deadline_ms = 5'000;

struct android_encoder final : public platform_encoder {
    android_encoder() = default;

    ~android_encoder() override {
        if (!finished && !cancelled) {
            cancel();
        }
    }

    android_encoder(const android_encoder &) = delete;
    android_encoder &operator=(const android_encoder &) = delete;
    android_encoder(android_encoder &&) = delete;
    android_encoder &operator=(android_encoder &&) = delete;

    bool open(const encoder::config &settings) override;
    bool write_video(const std::uint8_t *rgba) override;
    bool write_audio(const std::int16_t *pcm, std::size_t frames) override;
    bool finish() override;
    void cancel() override;
    [[nodiscard]] encoder_error error() const override { return last_error; }

    bool fail(encoder_error failure);
    bool configure_video();
    bool configure_audio();
    bool queue_video_frame(core::const_byte_span rgba, std::int64_t time);
    bool queue_eos(bool video);

    /// Waits for one codec input buffer and copies the next chunk of the range
    /// into it; the copied frame count lands in `chunk`, false ends the write.
    bool queue_audio_chunk(const std::int16_t *pcm,
                           const audio_chunk_range &range, std::size_t &chunk);

    bool drain(bool video);

    bool handle_output(bool video, std::size_t index,
                       const AMediaCodecBufferInfo &info);

    bool add_track(bool video);

    void drain_until_eos(bool video,
                         std::chrono::steady_clock::time_point deadline);

    void release_codecs();
    void teardown();

    android_muxer muxer;
    AMediaCodec *video_codec = nullptr;
    AMediaCodec *audio_codec = nullptr;
    bool video_eos = false;
    bool audio_eos = false;
    bool semi_planar = true;
    bool finished = false;
    bool cancelled = false;
    int width = 0;
    int height = 0;
    int video_stride = 0;
    int video_slice_height = 0;
    int frame_rate = 0;
    std::int64_t frame_index = 0;
    std::int64_t audio_frames = 0;
    encoder_error last_error = encoder_error::None;
};

bool android_encoder::open(const encoder::config &settings) {
    if (settings.path.empty() || settings.width <= 0 || settings.height <= 0 ||
        settings.frame_rate <= 0) {
        return fail(encoder_error::OpenFailed);
    }

    if ((settings.width % 2) != 0 || (settings.height % 2) != 0) {
        return fail(encoder_error::OpenFailed);
    }

    width = settings.width;
    height = settings.height;
    frame_rate = settings.frame_rate;

    if (!muxer.open(settings.path)) {
        teardown();
        return fail(encoder_error::OpenFailed);
    }

    if (!configure_video()) {
        teardown();
        return false;
    }

    if (!configure_audio()) {
        teardown();
        return false;
    }

    return true;
}

bool android_encoder::write_video(const std::uint8_t *rgba) {
    if (video_codec == nullptr || cancelled || finished || rgba == nullptr) {
        return fail(encoder_error::VideoFailed);
    }

    const std::int64_t time = frame_index * time_base / frame_rate;

    const std::span<const std::uint8_t> frame{
        rgba, static_cast<std::size_t>(width) *
                  static_cast<std::size_t>(height) * 4U};

    if (!queue_video_frame(std::as_bytes(frame), time)) {
        return false;
    }

    ++frame_index;

    return drain(false) && drain(true);
}

bool android_encoder::write_audio(const std::int16_t *pcm, std::size_t frames) {
    if (frames == 0) {
        return true;
    }

    if (audio_codec == nullptr || cancelled || finished || pcm == nullptr) {
        return fail(encoder_error::AudioFailed);
    }

    std::size_t offset = 0;

    while (offset < frames) {
        std::size_t chunk = 0;

        if (!queue_audio_chunk(pcm, {.frames = frames, .offset = offset},
                               chunk)) {
            return false;
        }

        offset += chunk;
    }

    return drain(false) && drain(true);
}

bool android_encoder::queue_audio_chunk(const std::int16_t *pcm,
                                        const audio_chunk_range &range,
                                        std::size_t &chunk) {
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(input_deadline_ms);

    for (;;) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return fail(encoder_error::AudioFailed);
        }

        const ssize_t index =
            AMediaCodec_dequeueInputBuffer(audio_codec, dequeue_timeout_us);

        if (index >= 0) {
            std::size_t capacity = 0;

            std::uint8_t *buffer = AMediaCodec_getInputBuffer(
                audio_codec, static_cast<std::size_t>(index), &capacity);

            const std::size_t capacity_frames =
                capacity / audio_bytes_per_frame;

            if (buffer == nullptr || capacity_frames == 0) {
                AMediaCodec_queueInputBuffer(
                    audio_codec, static_cast<std::size_t>(index), 0, 0, 0, 0);

                return fail(encoder_error::AudioFailed);
            }

            chunk = std::min(range.frames - range.offset, capacity_frames);

            const std::size_t byte_count = chunk * audio_bytes_per_frame;

            const auto *const source =
                std::next(pcm, static_cast<std::ptrdiff_t>(range.offset *
                                                           audio_channels));

            std::memcpy(buffer, source, byte_count);

            const std::int64_t time = audio_frames * time_base / audio_rate;

            audio_frames += static_cast<std::int64_t>(chunk);

            if (AMediaCodec_queueInputBuffer(
                    audio_codec, static_cast<std::size_t>(index), 0, byte_count,
                    static_cast<std::uint64_t>(time), 0) != AMEDIA_OK) {
                return fail(encoder_error::AudioFailed);
            }

            return true;
        }

        if (index != AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
            return fail(encoder_error::AudioFailed);
        }

        if (!drain(true) || !drain(false)) {
            return false;
        }
    }
}

bool android_encoder::finish() {
    if (finished || cancelled ||
        (video_codec == nullptr && audio_codec == nullptr)) {
        return fail(encoder_error::FinishFailed);
    }

    bool eos_queued = true;

    if (frame_index > 0 && !queue_eos(true)) {
        eos_queued = false;
    }

    if (audio_frames > 0 && !queue_eos(false)) {
        eos_queued = false;
    }

    if (eos_queued) {
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(flush_deadline_ms);

        if (frame_index > 0) {
            drain_until_eos(true, deadline);
        }

        if (audio_frames > 0) {
            drain_until_eos(false, deadline);
        }
    }

    if (!muxer.ensure_started(false) || !muxer.started()) {
        teardown();
        return fail(encoder_error::FinishFailed);
    }

    if (last_error != encoder_error::None) {
        teardown();
        return false;
    }

    if (!muxer.finish()) {
        release_codecs();
        return fail(encoder_error::FinishFailed);
    }

    release_codecs();
    finished = true;
    return true;
}

void android_encoder::cancel() {
    if (cancelled || finished) {
        return;
    }

    cancelled = true;
    teardown();
}

bool android_encoder::fail(encoder_error failure) {
    if (last_error == encoder_error::None) {
        last_error = failure;
    }

    return false;
}

bool android_encoder::configure_video() {
    const std::array<std::int32_t, 3> color_formats{
        video_color_format_semi_planar,
        video_color_format_planar,
        video_color_format_flexible,
    };

    AMediaFormat *format = AMediaFormat_new();

    if (format == nullptr) {
        return fail(encoder_error::OpenFailed);
    }

    AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, "video/avc");
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_WIDTH, width);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_HEIGHT, height);

    AMediaFormat_setInt32(
        format, AMEDIAFORMAT_KEY_BIT_RATE,
        static_cast<std::int32_t>(video_bitrate(
            {.width = width, .height = height, .frame_rate = frame_rate})));

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_FRAME_RATE, frame_rate);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, 1);

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE,
                          static_cast<std::int32_t>(yuv420_frame_bytes(
                              yuv420_aligned_dimension(width),
                              yuv420_aligned_dimension(height))));

    bool configured = false;

    for (const std::int32_t color_format : color_formats) {
        video_codec = AMediaCodec_createEncoderByType("video/avc");

        if (video_codec == nullptr) {
            break;
        }

        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_COLOR_FORMAT,
                              color_format);

        if (AMediaCodec_configure(video_codec, format, nullptr, nullptr,
                                  AMEDIACODEC_CONFIGURE_FLAG_ENCODE) ==
            AMEDIA_OK) {
            semi_planar = color_format != video_color_format_planar;
            configured = true;
            break;
        }

        AMediaCodec_delete(video_codec);
        video_codec = nullptr;
    }

    AMediaFormat_delete(format);

    if (!configured) {
        return fail(encoder_error::OpenFailed);
    }

    const codec_input_layout layout = query_codec_input_layout(
        video_codec, {.width = width, .height = height});

    video_stride = layout.stride;
    video_slice_height = layout.slice_height;

    if (AMediaCodec_start(video_codec) != AMEDIA_OK) {
        return fail(encoder_error::OpenFailed);
    }

    return true;
}

bool android_encoder::configure_audio() {
    audio_codec = AMediaCodec_createEncoderByType("audio/mp4a-latm");

    if (audio_codec == nullptr) {
        return fail(encoder_error::OpenFailed);
    }

    AMediaFormat *format = AMediaFormat_new();

    if (format == nullptr) {
        return fail(encoder_error::OpenFailed);
    }

    AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, "audio/mp4a-latm");
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_SAMPLE_RATE, audio_rate);

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_CHANNEL_COUNT,
                          audio_channels);

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_BIT_RATE, audio_bitrate);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_AAC_PROFILE, aac_profile_lc);

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE,
                          audio_max_input_size);

    const media_status_t configured =
        AMediaCodec_configure(audio_codec, format, nullptr, nullptr,
                              AMEDIACODEC_CONFIGURE_FLAG_ENCODE);

    AMediaFormat_delete(format);

    if (configured != AMEDIA_OK) {
        return fail(encoder_error::OpenFailed);
    }

    if (AMediaCodec_start(audio_codec) != AMEDIA_OK) {
        return fail(encoder_error::OpenFailed);
    }

    return true;
}

bool android_encoder::queue_video_frame(core::const_byte_span rgba,
                                        std::int64_t time) {
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(input_deadline_ms);

    const yuv420_layout layout{.width = width,
                               .height = height,
                               .stride = video_stride,
                               .slice_height = video_slice_height};

    const std::size_t needed = yuv420_layout_bytes(layout, semi_planar);

    for (;;) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return fail(encoder_error::VideoFailed);
        }

        const ssize_t index =
            AMediaCodec_dequeueInputBuffer(video_codec, dequeue_timeout_us);

        if (index >= 0) {
            std::size_t capacity = 0;

            std::uint8_t *buffer = AMediaCodec_getInputBuffer(
                video_codec, static_cast<std::size_t>(index), &capacity);

            if (buffer == nullptr || capacity < needed) {
                AMediaCodec_queueInputBuffer(
                    video_codec, static_cast<std::size_t>(index), 0, 0,
                    static_cast<std::uint64_t>(time), 0);

                return fail(encoder_error::VideoFailed);
            }

            const core::byte_span target =
                std::as_writable_bytes(std::span{buffer, needed});

            convert_rgba_to_yuv420(target, rgba, layout, semi_planar);

            if (AMediaCodec_queueInputBuffer(
                    video_codec, static_cast<std::size_t>(index), 0, needed,
                    static_cast<std::uint64_t>(time), 0) != AMEDIA_OK) {
                return fail(encoder_error::VideoFailed);
            }

            return true;
        }

        if (index != AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
            return fail(encoder_error::VideoFailed);
        }

        if (!drain(true) || !drain(false)) {
            return false;
        }
    }
}

bool android_encoder::queue_eos(bool video) {
    AMediaCodec *codec = video ? video_codec : audio_codec;

    if (codec == nullptr) {
        return true;
    }

    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(input_deadline_ms);

    for (;;) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return fail(video ? encoder_error::VideoFailed
                              : encoder_error::AudioFailed);
        }

        const ssize_t index =
            AMediaCodec_dequeueInputBuffer(codec, dequeue_timeout_us);

        if (index >= 0) {
            if (AMediaCodec_queueInputBuffer(
                    codec, static_cast<std::size_t>(index), 0, 0, 0,
                    AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != AMEDIA_OK) {
                return fail(video ? encoder_error::VideoFailed
                                  : encoder_error::AudioFailed);
            }

            return true;
        }

        if (index != AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
            return fail(video ? encoder_error::VideoFailed
                              : encoder_error::AudioFailed);
        }

        if (!drain(true) || !drain(false)) {
            return false;
        }
    }
}

bool android_encoder::drain(bool video) {
    AMediaCodec *codec = video ? video_codec : audio_codec;

    if (codec == nullptr) {
        return true;
    }

    for (;;) {
        AMediaCodecBufferInfo info{};
        const ssize_t index = AMediaCodec_dequeueOutputBuffer(codec, &info, 0);

        if (index == AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
            return true;
        }

        if (index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            if (!add_track(video)) {
                return false;
            }

            continue;
        }

        if (index == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) {
            continue;
        }

        if (index < 0) {
            return fail(video ? encoder_error::VideoFailed
                              : encoder_error::AudioFailed);
        }

        const bool ok =
            handle_output(video, static_cast<std::size_t>(index), info);

        if ((info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0) {
            if (video) {
                video_eos = true;
            } else {
                audio_eos = true;
            }

            return ok;
        }

        if (!ok) {
            return false;
        }
    }
}

bool android_encoder::handle_output(bool video, std::size_t index,
                                    const AMediaCodecBufferInfo &info) {
    AMediaCodec *codec = video ? video_codec : audio_codec;
    bool ok = true;

    const bool skip = info.size <= 0 ||
                      (info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG) != 0;

    if (!skip) {
        std::size_t capacity = 0;

        std::uint8_t *buffer =
            AMediaCodec_getOutputBuffer(codec, index, &capacity);

        if (buffer == nullptr) {
            ok = fail(video ? encoder_error::VideoFailed
                            : encoder_error::AudioFailed);
        } else {
            AMediaCodecBufferInfo payload = info;
            payload.offset = 0;

            if (!muxer.write(
                    video,
                    std::next(buffer, static_cast<std::ptrdiff_t>(info.offset)),
                    payload)) {
                ok = fail(encoder_error::FinishFailed);
            }
        }
    }

    if (AMediaCodec_releaseOutputBuffer(codec, index, false) != AMEDIA_OK) {
        ok = fail(video ? encoder_error::VideoFailed
                        : encoder_error::AudioFailed);
    }

    return ok;
}

bool android_encoder::add_track(bool video) {
    if (muxer.has_track(video)) {
        return true;
    }

    AMediaCodec *codec = video ? video_codec : audio_codec;
    AMediaFormat *format = AMediaCodec_getOutputFormat(codec);

    if (format == nullptr) {
        return fail(video ? encoder_error::VideoFailed
                          : encoder_error::AudioFailed);
    }

    if (!muxer.add_track(video, format)) {
        return fail(video ? encoder_error::VideoFailed
                          : encoder_error::AudioFailed);
    }

    return muxer.ensure_started(true) ? true
                                      : fail(encoder_error::FinishFailed);
}

void android_encoder::drain_until_eos(
    bool video, std::chrono::steady_clock::time_point deadline) {
    for (;;) {
        if (video ? video_eos : audio_eos) {
            return;
        }

        if (std::chrono::steady_clock::now() >= deadline) {
            return;
        }

        if (!drain(video) || !drain(!video)) {
            return;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void android_encoder::release_codecs() {
    if (video_codec != nullptr) {
        AMediaCodec_stop(video_codec);
        AMediaCodec_delete(video_codec);
        video_codec = nullptr;
    }

    if (audio_codec != nullptr) {
        AMediaCodec_stop(audio_codec);
        AMediaCodec_delete(audio_codec);
        audio_codec = nullptr;
    }
}

void android_encoder::teardown() {
    release_codecs();
    muxer.abort();
}
} // namespace

std::unique_ptr<platform_encoder> create_platform_encoder() {
    return std::make_unique<android_encoder>();
}

bool platform_encoder_available() { return true; }
} // namespace manotete::engine::video::video_detail
