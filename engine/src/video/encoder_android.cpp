#include "mano/engine/video/encoder_platform.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <media/NdkMediaMuxer.h>
#include <unistd.h>

#include "mano/engine/platform/file.h"
#include "mano/engine/platform/paths.h"
#include "mano/engine/video/codec_input_layout.h"
#include "mano/engine/video/pending_samples.h"
#include "mano/engine/video/video_bitrate.h"
#include "mano/engine/video/yuv420.h"

namespace mano::engine::video::video_detail {

namespace {

constexpr std::int64_t time_base = 1'000'000;

constexpr int audio_rate = 48'000;
constexpr int audio_channels = 2;

constexpr std::size_t audio_bytes_per_frame = 4;

constexpr std::int32_t audio_bitrate = 128'000;
constexpr std::int32_t audio_max_input_size = 16'384;
constexpr std::int32_t aac_profile_lc = 2;

constexpr std::int32_t video_color_format_semi_planar = 0x15;
constexpr std::int32_t video_color_format_planar = 0x13;
constexpr std::int32_t video_color_format_flexible = 0x7F000789;

constexpr std::int64_t dequeue_timeout_us = 10'000;
constexpr std::int64_t input_deadline_ms = 2'000;
constexpr std::int64_t flush_deadline_ms = 5'000;
constexpr std::size_t max_pending_bytes = 32u * 1024u * 1024u;

bool is_content_uri(const std::string &path) {
    return path.rfind("content://", 0) == 0;
}

std::string make_temp_path() {
    const std::string directory = platform::pref_directory();

    if (directory.empty()) {
        return {};
    }

    static std::atomic<unsigned> counter{0};

    const auto stamp =
        std::chrono::steady_clock::now().time_since_epoch().count();

    const std::string name = "video-" + std::to_string(stamp) + "-" +
                             std::to_string(counter.fetch_add(1)) + ".mp4";

    return platform::file::join(directory, name);
}

class android_encoder final : public platform_encoder {
  public:
    ~android_encoder() override {
        if (!finished_ && !cancelled_) {
            cancel();
        }
    }

    bool open(const encoder::config &settings) override;
    bool write_video(const std::uint8_t *rgba) override;
    bool write_audio(const std::int16_t *pcm, std::size_t frames) override;
    bool finish() override;
    void cancel() override;
    encoder_error error() const override { return error_; }

  private:
    bool fail(encoder_error failure);
    bool create_muxer();
    bool configure_video();
    bool configure_audio();
    bool queue_video_frame(const std::uint8_t *rgba, std::int64_t time);
    bool queue_eos(bool video);
    bool drain(bool video);

    bool handle_output(bool video, std::size_t index,
                       const AMediaCodecBufferInfo &info);

    bool write_encoded(bool video, const std::uint8_t *data,
                       const AMediaCodecBufferInfo &info);

    bool buffer_encoded(bool video, const std::uint8_t *data,
                        const AMediaCodecBufferInfo &info);

    bool add_track(bool video);
    bool maybe_start(bool require_both);
    bool flush_pending();

    void drain_until_eos(bool video,
                         std::chrono::steady_clock::time_point deadline);

    void release_codecs();
    void release_muxer();
    void close_file();
    void teardown(bool remove_file);

    AMediaMuxer *muxer_ = nullptr;
    AMediaCodec *video_codec_ = nullptr;
    AMediaCodec *audio_codec_ = nullptr;
    ssize_t video_track_ = -1;
    ssize_t audio_track_ = -1;
    bool muxer_started_ = false;
    bool video_eos_ = false;
    bool audio_eos_ = false;
    bool semi_planar_ = true;
    bool finished_ = false;
    bool cancelled_ = false;
    int fd_ = -1;
    int width_ = 0;
    int height_ = 0;
    int video_stride_ = 0;
    int video_slice_height_ = 0;
    int frame_rate_ = 0;
    std::int64_t frame_index_ = 0;
    std::int64_t audio_frames_ = 0;
    pending_samples pending_;
    std::string target_;
    std::string temp_;
    bool target_is_uri_ = false;
    encoder_error error_ = encoder_error::None;
};

bool android_encoder::open(const encoder::config &settings) {
    if (settings.path.empty() || settings.width <= 0 || settings.height <= 0 ||
        settings.frame_rate <= 0) {
        return fail(encoder_error::OpenFailed);
    }

    if ((settings.width % 2) != 0 || (settings.height % 2) != 0) {
        return fail(encoder_error::OpenFailed);
    }

    width_ = settings.width;
    height_ = settings.height;
    frame_rate_ = settings.frame_rate;
    target_ = settings.path;
    target_is_uri_ = is_content_uri(target_);
    temp_ = target_is_uri_ ? make_temp_path() : target_;
    pending_.limit = max_pending_bytes;

    if (temp_.empty() || !create_muxer()) {
        teardown(true);
        return false;
    }

    if (!configure_video()) {
        teardown(true);
        return false;
    }

    if (!configure_audio()) {
        teardown(true);
        return false;
    }

    return true;
}

bool android_encoder::write_video(const std::uint8_t *rgba) {
    if (video_codec_ == nullptr || cancelled_ || finished_ || rgba == nullptr) {
        return fail(encoder_error::VideoFailed);
    }

    const std::int64_t time = frame_index_ * time_base / frame_rate_;

    if (!queue_video_frame(rgba, time)) {
        return false;
    }

    ++frame_index_;

    return drain(false) && drain(true);
}

bool android_encoder::write_audio(const std::int16_t *pcm, std::size_t frames) {
    if (frames == 0) {
        return true;
    }

    if (audio_codec_ == nullptr || cancelled_ || finished_ || pcm == nullptr) {
        return fail(encoder_error::AudioFailed);
    }

    std::size_t offset = 0;

    while (offset < frames) {
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(input_deadline_ms);

        for (;;) {
            if (std::chrono::steady_clock::now() >= deadline) {
                return fail(encoder_error::AudioFailed);
            }

            const ssize_t index = AMediaCodec_dequeueInputBuffer(
                audio_codec_, dequeue_timeout_us);

            if (index >= 0) {
                std::size_t capacity = 0;

                std::uint8_t *buffer = AMediaCodec_getInputBuffer(
                    audio_codec_, static_cast<std::size_t>(index), &capacity);

                const std::size_t capacity_frames =
                    capacity / audio_bytes_per_frame;

                if (buffer == nullptr || capacity_frames == 0) {
                    AMediaCodec_queueInputBuffer(
                        audio_codec_, static_cast<std::size_t>(index), 0, 0, 0,
                        0);

                    return fail(encoder_error::AudioFailed);
                }

                const std::size_t chunk =
                    std::min(frames - offset, capacity_frames);

                const std::size_t byte_count = chunk * audio_bytes_per_frame;
                std::memcpy(buffer, pcm + offset * audio_channels, byte_count);

                const std::int64_t time =
                    audio_frames_ * time_base / audio_rate;

                audio_frames_ += static_cast<std::int64_t>(chunk);

                if (AMediaCodec_queueInputBuffer(
                        audio_codec_, static_cast<std::size_t>(index), 0,
                        byte_count, static_cast<std::uint64_t>(time),
                        0) != AMEDIA_OK) {
                    return fail(encoder_error::AudioFailed);
                }

                offset += chunk;
                break;
            }

            if (index != AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
                return fail(encoder_error::AudioFailed);
            }

            if (!drain(true) || !drain(false)) {
                return false;
            }
        }
    }

    return drain(false) && drain(true);
}

bool android_encoder::finish() {
    if (finished_ || cancelled_ ||
        (video_codec_ == nullptr && audio_codec_ == nullptr)) {
        return fail(encoder_error::FinishFailed);
    }

    bool eos_queued = true;

    if (frame_index_ > 0 && !queue_eos(true)) {
        eos_queued = false;
    }

    if (audio_frames_ > 0 && !queue_eos(false)) {
        eos_queued = false;
    }

    if (eos_queued) {
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(flush_deadline_ms);

        if (frame_index_ > 0) {
            drain_until_eos(true, deadline);
        }

        if (audio_frames_ > 0) {
            drain_until_eos(false, deadline);
        }
    }

    if (!maybe_start(false)) {
        teardown(true);
        return false;
    }

    if (!muxer_started_) {
        fail(encoder_error::FinishFailed);
    }

    if (muxer_started_) {
        if (AMediaMuxer_stop(muxer_) != AMEDIA_OK) {
            fail(encoder_error::FinishFailed);
        }

        muxer_started_ = false;
    }

    release_codecs();
    release_muxer();
    close_file();

    if (error_ != encoder_error::None) {
        if (!temp_.empty()) {
            platform::file::remove(temp_);
        }

        return false;
    }

    if (target_is_uri_) {
        if (!platform::file::copy_stream(temp_, target_)) {
            platform::file::remove(temp_);
            return fail(encoder_error::FinishFailed);
        }

        platform::file::remove(temp_);
    }

    finished_ = true;
    return true;
}

void android_encoder::cancel() {
    if (cancelled_ || finished_) {
        return;
    }

    cancelled_ = true;
    teardown(true);
}

bool android_encoder::fail(encoder_error failure) {
    if (error_ == encoder_error::None) {
        error_ = failure;
    }

    return false;
}

bool android_encoder::create_muxer() {
    fd_ = ::open(temp_.c_str(), O_CREAT | O_RDWR | O_TRUNC, 0644);

    if (fd_ < 0) {
        return fail(encoder_error::OpenFailed);
    }

    muxer_ = AMediaMuxer_new(fd_, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);

    if (muxer_ == nullptr) {
        return fail(encoder_error::OpenFailed);
    }

    return true;
}

bool android_encoder::configure_video() {
    constexpr std::array<std::int32_t, 3> color_formats{
        video_color_format_semi_planar, video_color_format_planar,
        video_color_format_flexible};

    AMediaFormat *format = AMediaFormat_new();

    if (format == nullptr) {
        return fail(encoder_error::OpenFailed);
    }

    AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, "video/avc");
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_WIDTH, width_);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_HEIGHT, height_);

    AMediaFormat_setInt32(
        format, AMEDIAFORMAT_KEY_BIT_RATE,
        static_cast<std::int32_t>(video_bitrate(width_, height_, frame_rate_)));

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_FRAME_RATE, frame_rate_);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, 1);

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE,
                          static_cast<std::int32_t>(yuv420_frame_bytes(
                              yuv420_aligned_dimension(width_),
                              yuv420_aligned_dimension(height_))));

    bool configured = false;

    for (const std::int32_t color_format : color_formats) {
        video_codec_ = AMediaCodec_createEncoderByType("video/avc");

        if (video_codec_ == nullptr) {
            break;
        }

        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_COLOR_FORMAT,
                              color_format);

        if (AMediaCodec_configure(video_codec_, format, nullptr, nullptr,
                                  AMEDIACODEC_CONFIGURE_FLAG_ENCODE) ==
            AMEDIA_OK) {
            semi_planar_ = color_format != video_color_format_planar;
            configured = true;
            break;
        }

        AMediaCodec_delete(video_codec_);
        video_codec_ = nullptr;
    }

    AMediaFormat_delete(format);

    if (!configured) {
        return fail(encoder_error::OpenFailed);
    }

    const codec_input_layout layout =
        query_codec_input_layout(video_codec_, width_, height_);

    video_stride_ = layout.stride;
    video_slice_height_ = layout.slice_height;

    if (AMediaCodec_start(video_codec_) != AMEDIA_OK) {
        return fail(encoder_error::OpenFailed);
    }

    return true;
}

bool android_encoder::configure_audio() {
    audio_codec_ = AMediaCodec_createEncoderByType("audio/mp4a-latm");

    if (audio_codec_ == nullptr) {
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
        AMediaCodec_configure(audio_codec_, format, nullptr, nullptr,
                              AMEDIACODEC_CONFIGURE_FLAG_ENCODE);

    AMediaFormat_delete(format);

    if (configured != AMEDIA_OK) {
        return fail(encoder_error::OpenFailed);
    }

    if (AMediaCodec_start(audio_codec_) != AMEDIA_OK) {
        return fail(encoder_error::OpenFailed);
    }

    return true;
}

bool android_encoder::queue_video_frame(const std::uint8_t *rgba,
                                        std::int64_t time) {
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(input_deadline_ms);

    const std::size_t needed = yuv420_layout_bytes(
        width_, height_, video_stride_, video_slice_height_, semi_planar_);

    for (;;) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return fail(encoder_error::VideoFailed);
        }

        const ssize_t index =
            AMediaCodec_dequeueInputBuffer(video_codec_, dequeue_timeout_us);

        if (index >= 0) {
            std::size_t capacity = 0;

            std::uint8_t *buffer = AMediaCodec_getInputBuffer(
                video_codec_, static_cast<std::size_t>(index), &capacity);

            if (buffer == nullptr || capacity < needed) {
                AMediaCodec_queueInputBuffer(
                    video_codec_, static_cast<std::size_t>(index), 0, 0,
                    static_cast<std::uint64_t>(time), 0);

                return fail(encoder_error::VideoFailed);
            }

            convert_rgba_to_yuv420(buffer, rgba, width_, height_, video_stride_,
                                   video_slice_height_, semi_planar_);

            if (AMediaCodec_queueInputBuffer(
                    video_codec_, static_cast<std::size_t>(index), 0, needed,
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
    AMediaCodec *codec = video ? video_codec_ : audio_codec_;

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
    AMediaCodec *codec = video ? video_codec_ : audio_codec_;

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
                video_eos_ = true;
            } else {
                audio_eos_ = true;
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
    AMediaCodec *codec = video ? video_codec_ : audio_codec_;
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
            ok = write_encoded(video, buffer + info.offset, payload);
        }
    }

    if (AMediaCodec_releaseOutputBuffer(codec, index, false) != AMEDIA_OK) {
        ok = fail(video ? encoder_error::VideoFailed
                        : encoder_error::AudioFailed);
    }

    return ok;
}

bool android_encoder::write_encoded(bool video, const std::uint8_t *data,
                                    const AMediaCodecBufferInfo &info) {
    if (!muxer_started_) {
        return buffer_encoded(video, data, info);
    }

    const ssize_t track = video ? video_track_ : audio_track_;

    if (track < 0) {
        return true;
    }

    if (AMediaMuxer_writeSampleData(muxer_, static_cast<std::size_t>(track),
                                    data, &info) != AMEDIA_OK) {
        return fail(encoder_error::FinishFailed);
    }

    return true;
}

bool android_encoder::buffer_encoded(bool video, const std::uint8_t *data,
                                     const AMediaCodecBufferInfo &info) {
    if (!append_pending_sample(pending_, video, info, data)) {
        return fail(encoder_error::FinishFailed);
    }

    return true;
}

bool android_encoder::add_track(bool video) {
    if ((video ? video_track_ : audio_track_) >= 0) {
        return true;
    }

    AMediaCodec *codec = video ? video_codec_ : audio_codec_;
    AMediaFormat *format = AMediaCodec_getOutputFormat(codec);

    if (format == nullptr) {
        return fail(video ? encoder_error::VideoFailed
                          : encoder_error::AudioFailed);
    }

    const ssize_t track = AMediaMuxer_addTrack(muxer_, format);
    AMediaFormat_delete(format);

    if (track < 0) {
        return fail(video ? encoder_error::VideoFailed
                          : encoder_error::AudioFailed);
    }

    if (video) {
        video_track_ = track;
    } else {
        audio_track_ = track;
    }

    return maybe_start(true);
}

bool android_encoder::maybe_start(bool require_both) {
    if (muxer_started_) {
        return true;
    }

    const bool has_video = video_track_ >= 0;
    const bool has_audio = audio_track_ >= 0;

    if ((require_both && (!has_video || !has_audio)) ||
        (!has_video && !has_audio)) {
        return true;
    }

    if (muxer_ == nullptr) {
        return fail(encoder_error::FinishFailed);
    }

    if (AMediaMuxer_start(muxer_) != AMEDIA_OK) {
        return fail(encoder_error::FinishFailed);
    }

    muxer_started_ = true;

    return flush_pending();
}

bool android_encoder::flush_pending() {
    if (!flush_pending_samples(pending_, muxer_, video_track_, audio_track_)) {
        return fail(encoder_error::FinishFailed);
    }

    return true;
}

void android_encoder::drain_until_eos(
    bool video, std::chrono::steady_clock::time_point deadline) {
    for (;;) {
        if (video ? video_eos_ : audio_eos_) {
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
    if (video_codec_ != nullptr) {
        AMediaCodec_stop(video_codec_);
        AMediaCodec_delete(video_codec_);
        video_codec_ = nullptr;
    }

    if (audio_codec_ != nullptr) {
        AMediaCodec_stop(audio_codec_);
        AMediaCodec_delete(audio_codec_);
        audio_codec_ = nullptr;
    }
}

void android_encoder::release_muxer() {
    if (muxer_ == nullptr) {
        return;
    }

    if (muxer_started_) {
        AMediaMuxer_stop(muxer_);
        muxer_started_ = false;
    }

    AMediaMuxer_delete(muxer_);
    muxer_ = nullptr;
}

void android_encoder::close_file() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

void android_encoder::teardown(bool remove_file) {
    release_codecs();
    release_muxer();
    close_file();

    if (remove_file && !temp_.empty()) {
        platform::file::remove(temp_);
    }
}

} // namespace

std::unique_ptr<platform_encoder> create_platform_encoder() {
    return std::make_unique<android_encoder>();
}

bool platform_encoder_available() { return true; }

} // namespace mano::engine::video::video_detail
