#include "manotete/engine/video/windows_encoder.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <ranges>
#include <span>
#include <string>

#define NOMINMAX
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <windows.h>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/video/mf_com_ptr.h"
#include "manotete/engine/video/mf_foundation.h"
#include "manotete/engine/video/mf_media_type.h"
#include "manotete/engine/video/mf_sample.h"
#include "manotete/engine/video/video_bitrate.h"

namespace manotete::engine::video::video_detail {
/// Media Foundation sample times are 100 ns ticks.
constexpr std::int64_t encoder_time_base = 10'000'000;

struct windows_encoder::impl {
    mf_com_ptr<IMFSinkWriter> writer;
    mf_com_ptr<IMFByteStream> stream;
    DWORD video_stream = 0;
    DWORD audio_stream = 0;
    bool video_ready = false;
    bool audio_ready = false;
    int width = 0;
    int height = 0;
    int frame_rate = 0;
    std::string path;

    /// @throws std::filesystem::filesystem_error on failure.
    bool create_output() {
        const std::filesystem::path native =
            platform::file::file_io::native_path(path);

        if (native.empty()) {
            return false;
        }

        if (FAILED(MFCreateFile(MF_ACCESSMODE_READWRITE,
                                MF_OPENMODE_DELETE_IF_EXIST, MF_FILEFLAGS_NONE,
                                native.c_str(), stream.put()))) {
            return false;
        }

        mf_com_ptr<IMFAttributes> attributes;

        if (FAILED(MFCreateAttributes(attributes.put(), 3))) {
            return false;
        }

        if (FAILED(attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE,
                                       MFTranscodeContainerType_MPEG4)) ||
            FAILED(attributes->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING,
                                         TRUE))) {
            return false;
        }

        if (FAILED(MFCreateSinkWriterFromURL(nullptr, stream.get(),
                                             attributes.get(), writer.put()))) {
            return false;
        }

        if (!create_video_stream() || !create_audio_stream()) {
            return false;
        }

        if (FAILED(writer->BeginWriting())) {
            return false;
        }

        return true;
    }

    bool create_video_stream() {
        const video_mode mode{
            .width = width,
            .height = height,
            .frame_rate = frame_rate,
        };

        mf_media_type output;

        if (!output.create_video(MFVideoFormat_H264, mode) ||
            !output.set_uint32(MF_MT_AVG_BITRATE,
                               static_cast<UINT32>(video_bitrate({
                                   .width = width,
                                   .height = height,
                                   .frame_rate = frame_rate,
                               })))) {
            return false;
        }

        if (FAILED(writer->AddStream(output.get(), &video_stream))) {
            return false;
        }

        mf_media_type input;

        if (!input.create_video_input(mode)) {
            return false;
        }

        if (FAILED(writer->SetInputMediaType(video_stream, input.get(),
                                             nullptr))) {
            return false;
        }

        video_ready = true;
        return true;
    }

    bool create_audio_stream() {
        mf_media_type output;

        if (!output.create_audio_output()) {
            return false;
        }

        if (FAILED(writer->AddStream(output.get(), &audio_stream))) {
            return false;
        }

        mf_media_type input;

        if (!input.create_audio_input()) {
            return false;
        }

        if (FAILED(writer->SetInputMediaType(audio_stream, input.get(),
                                             nullptr))) {
            return false;
        }

        audio_ready = true;
        return true;
    }

    void release_output() {
        writer.reset();
        stream.reset();
    }
};

windows_encoder::windows_encoder() : impl_(std::make_unique<impl>()) {}

windows_encoder::~windows_encoder() { cancel(); }

std::int64_t windows_encoder::time_base() const { return encoder_time_base; }

bool windows_encoder::do_open(const encoder::config &settings) {
    impl_->width = settings.width;
    impl_->height = settings.height;
    impl_->frame_rate = settings.frame_rate;
    impl_->path = settings.path;

    if (!mf_foundation::instance().ready()) {
        return false;
    }

    if (!impl_->create_output()) {
        impl_->release_output();
        platform::file::file_io::remove(impl_->path);
        return fail(encoder_error::OpenFailed);
    }

    return true;
}

bool windows_encoder::do_write_video(const video_frame_request &frame) {
    if (!impl_->video_ready || frame.rgba == nullptr) {
        return fail(encoder_error::VideoFailed);
    }

    if (!mf_foundation::com_ready()) {
        return fail(encoder_error::VideoFailed);
    }

    const std::size_t pixel_count = static_cast<std::size_t>(impl_->width) *
                                    static_cast<std::size_t>(impl_->height);

    const auto byte_count = static_cast<DWORD>(pixel_count * 4U);

    mf_sample sample;
    BYTE *destination = nullptr;

    if (!sample.lock(byte_count, destination)) {
        return fail(encoder_error::VideoFailed);
    }

    const std::span<const std::uint8_t> source{frame.rgba, pixel_count * 4};
    const std::span<std::uint8_t> target{destination, pixel_count * 4};

    for (std::size_t pixel = 0; pixel < pixel_count; ++pixel) {
        std::array<std::uint8_t, 4> texel{};
        std::ranges::copy(source.subspan(pixel * 4, 4), texel.begin());

        const std::array swapped = {
            texel.at(2),
            texel.at(1),
            texel.at(0),
            texel.at(3),
        };

        std::ranges::copy(swapped, target.subspan(pixel * 4, 4).begin());
    }

    if (!sample.write(impl_->writer.get(), {
                                               .stream = impl_->video_stream,
                                               .byte_count = byte_count,
                                               .start = frame.timestamp,
                                               .duration = frame.duration,
                                           })) {
        return fail(encoder_error::VideoFailed);
    }

    return true;
}

bool windows_encoder::do_write_audio(const std::int16_t *pcm,
                                     std::size_t frames) {
    if (!impl_->audio_ready || pcm == nullptr) {
        return fail(encoder_error::AudioFailed);
    }

    if (!mf_foundation::com_ready()) {
        return fail(encoder_error::AudioFailed);
    }

    const auto byte_count = static_cast<DWORD>(frames * encoder_audio_channels *
                                               sizeof(std::int16_t));

    mf_sample sample;
    BYTE *destination = nullptr;

    if (!sample.lock(byte_count, destination)) {
        return fail(encoder_error::AudioFailed);
    }

    std::memcpy(destination, pcm, byte_count);

    const std::int64_t start = audio_timestamp();
    advance_audio_frames(static_cast<std::int64_t>(frames));
    const std::int64_t duration = audio_timestamp() - start;

    if (!sample.write(impl_->writer.get(), {
                                               .stream = impl_->audio_stream,
                                               .byte_count = byte_count,
                                               .start = start,
                                               .duration = duration,
                                           })) {
        return fail(encoder_error::AudioFailed);
    }

    return true;
}

bool windows_encoder::do_finish() {
    if (!impl_->writer) {
        return fail(encoder_error::FinishFailed);
    }

    if (!mf_foundation::com_ready()) {
        return fail(encoder_error::FinishFailed);
    }

    const HRESULT finalized = impl_->writer->Finalize();
    impl_->release_output();

    if (FAILED(finalized) || error() != encoder_error::None) {
        fail(encoder_error::FinishFailed);
        platform::file::file_io::remove(impl_->path);
        return false;
    }

    return true;
}

void windows_encoder::do_cancel() {
    impl_->release_output();

    if (!impl_->path.empty()) {
        platform::file::file_io::remove(impl_->path);
    }
}

std::unique_ptr<platform_encoder> create_platform_encoder() {
    return std::make_unique<windows_encoder>();
}

bool platform_encoder_available() { return true; }
} // namespace manotete::engine::video::video_detail
