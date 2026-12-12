#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>

#include "manotete/engine/video/encoder_platform.h"

#define NOMINMAX
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <windows.h>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/video/video_bitrate.h"

namespace manotete::engine::video::video_detail {
namespace {
/** Media Foundation sample times are 100 ns ticks. */
constexpr std::int64_t time_base = 10'000'000;

constexpr int audio_rate = 48'000;
constexpr int audio_channels = 2;

constexpr int audio_bits_per_sample = 16;

constexpr std::uint32_t audio_pcm_bytes_per_second = 192'000;
constexpr std::uint32_t audio_aac_bytes_per_second = 16'000;
constexpr std::uint32_t audio_block_alignment = 4;

constexpr std::size_t audio_chunk_frames = 16'384;

template <typename type> class com_ptr {
  public:
    com_ptr() = default;
    com_ptr(const com_ptr &) = delete;
    com_ptr &operator=(const com_ptr &) = delete;

    ~com_ptr() { reset(); }

    [[nodiscard]] type *get() const { return pointer_; }

    type **put() {
        reset();
        return &pointer_;
    }

    type *operator->() const { return pointer_; }

    explicit operator bool() const { return pointer_ != nullptr; }

    void reset() {
        if (pointer_ != nullptr) {
            pointer_->Release();
            pointer_ = nullptr;
        }
    }

  private:
    type *pointer_ = nullptr;
};

std::once_flag mf_start_flag;
HRESULT mf_start_status = E_FAIL;

bool media_foundation_ready() {
    std::call_once(mf_start_flag, [] {
        mf_start_status = MFStartup(MF_VERSION, MFSTARTUP_FULL);
    });

    return SUCCEEDED(mf_start_status);
}

/** Media Foundation needs COM on the calling thread, which is a worker thread
    the game creates and the encoder does not own. */
class com_apartment {
  public:
    com_apartment() : result_(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}

    ~com_apartment() {
        if (SUCCEEDED(result_)) {
            CoUninitialize();
        }
    }

    com_apartment(const com_apartment &) = delete;
    com_apartment &operator=(const com_apartment &) = delete;

    [[nodiscard]] bool usable() const {
        return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE;
    }

  private:
    HRESULT result_;
};

bool com_ready() {
    thread_local com_apartment apartment;
    return apartment.usable();
}

/** The frame geometry and rate an encoder negotiates into a media type. */
struct video_mode {
    int width = 0;
    int height = 0;
    int frame_rate = 0;
};

void fill_video_type(IMFMediaType *type, const GUID &subtype,
                     const video_mode &mode) {
    type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    type->SetGUID(MF_MT_SUBTYPE, subtype);
    type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);

    MFSetAttributeSize(type, MF_MT_FRAME_SIZE, static_cast<UINT32>(mode.width),
                       static_cast<UINT32>(mode.height));

    MFSetAttributeRatio(type, MF_MT_FRAME_RATE,
                        static_cast<UINT32>(mode.frame_rate), 1);

    MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
}

bool create_locked_buffer(com_ptr<IMFMediaBuffer> &buffer, DWORD byte_count,
                          BYTE *&data) {
    if (FAILED(MFCreateMemoryBuffer(byte_count, buffer.put()))) {
        return false;
    }

    DWORD capacity = 0;

    if (FAILED(buffer->Lock(&data, &capacity, nullptr))) {
        return false;
    }

    if (data == nullptr || capacity < byte_count) {
        buffer->Unlock();
        return false;
    }

    return true;
}

bool finish_sample(com_ptr<IMFMediaBuffer> &buffer, com_ptr<IMFSample> &sample,
                   DWORD byte_count) {
    if (FAILED(buffer->Unlock()) ||
        FAILED(buffer->SetCurrentLength(byte_count))) {
        return false;
    }

    if (FAILED(MFCreateSample(sample.put())) ||
        FAILED(sample->AddBuffer(buffer.get()))) {
        return false;
    }

    return true;
}

bool write_timed_sample(IMFSinkWriter *writer, DWORD stream, IMFSample *sample,
                        std::int64_t start, std::int64_t duration) {
    if (FAILED(sample->SetSampleTime(start)) ||
        FAILED(sample->SetSampleDuration(duration)) ||
        FAILED(writer->WriteSample(stream, sample))) {
        return false;
    }

    return true;
}

class windows_encoder final : public platform_encoder {
  public:
    ~windows_encoder() override {
        if (!finished_ && !cancelled_) {
            cancel();
        }
    }

    bool open(const encoder::config &settings) override;
    bool write_video(const std::uint8_t *rgba) override;
    bool write_audio(const std::int16_t *pcm, std::size_t frames) override;
    bool finish() override;
    void cancel() override;
    [[nodiscard]] encoder_error error() const override { return error_; }

  private:
    bool fail(encoder_error failure);
    bool create_output();
    bool create_video_stream();
    bool create_audio_stream();
    void release_output();

    com_ptr<IMFSinkWriter> writer_;
    com_ptr<IMFByteStream> stream_;
    DWORD video_stream_ = 0;
    DWORD audio_stream_ = 0;
    encoder_error error_ = encoder_error::None;
    bool video_ready_ = false;
    bool audio_ready_ = false;
    bool finished_ = false;
    bool cancelled_ = false;
    int width_ = 0;
    int height_ = 0;
    int frame_rate_ = 0;
    std::int64_t frame_index_ = 0;
    std::int64_t audio_frames_ = 0;
    std::string path_;
};

bool windows_encoder::open(const encoder::config &settings) {
    if (settings.path.empty() || settings.width <= 0 || settings.height <= 0 ||
        settings.frame_rate <= 0) {
        return fail(encoder_error::OpenFailed);
    }

    width_ = settings.width;
    height_ = settings.height;
    frame_rate_ = settings.frame_rate;
    path_ = settings.path;

    if (!com_ready() || !media_foundation_ready()) {
        return fail(encoder_error::OpenFailed);
    }

    if (!create_output()) {
        release_output();
        platform::file::remove(path_);
        return false;
    }

    return true;
}

bool windows_encoder::write_video(const std::uint8_t *rgba) {
    if (cancelled_ || finished_ || !video_ready_ || rgba == nullptr) {
        return fail(encoder_error::VideoFailed);
    }

    if (!com_ready()) {
        return fail(encoder_error::VideoFailed);
    }

    const std::size_t pixel_count =
        static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);

    const auto byte_count = static_cast<DWORD>(pixel_count * 4u);

    com_ptr<IMFMediaBuffer> buffer;
    BYTE *destination = nullptr;

    if (!create_locked_buffer(buffer, byte_count, destination)) {
        return fail(encoder_error::VideoFailed);
    }

    for (std::size_t index = 0; index < pixel_count; ++index) {
        destination[index * 4 + 0] = rgba[index * 4 + 2];
        destination[index * 4 + 1] = rgba[index * 4 + 1];
        destination[index * 4 + 2] = rgba[index * 4 + 0];
        destination[index * 4 + 3] = rgba[index * 4 + 3];
    }

    com_ptr<IMFSample> sample;

    if (!finish_sample(buffer, sample, byte_count)) {
        return fail(encoder_error::VideoFailed);
    }

    const std::int64_t timestamp = frame_index_ * time_base / frame_rate_;
    const std::int64_t duration = time_base / frame_rate_;

    if (!write_timed_sample(writer_.get(), video_stream_, sample.get(),
                            timestamp, duration)) {
        return fail(encoder_error::VideoFailed);
    }

    ++frame_index_;
    return true;
}

bool windows_encoder::write_audio(const std::int16_t *pcm, std::size_t frames) {
    if (frames == 0) {
        return true;
    }

    if (cancelled_ || finished_ || !audio_ready_ || pcm == nullptr) {
        return fail(encoder_error::AudioFailed);
    }

    if (!com_ready()) {
        return fail(encoder_error::AudioFailed);
    }

    std::size_t offset = 0;

    while (offset < frames) {
        const std::size_t chunk = std::min(frames - offset, audio_chunk_frames);

        const auto byte_count =
            static_cast<DWORD>(chunk * audio_channels * sizeof(std::int16_t));

        com_ptr<IMFMediaBuffer> buffer;
        BYTE *destination = nullptr;

        if (!create_locked_buffer(buffer, byte_count, destination)) {
            return fail(encoder_error::AudioFailed);
        }

        std::memcpy(destination, pcm + offset * audio_channels, byte_count);

        com_ptr<IMFSample> sample;

        if (!finish_sample(buffer, sample, byte_count)) {
            return fail(encoder_error::AudioFailed);
        }

        const std::int64_t start = audio_frames_ * time_base / audio_rate;
        audio_frames_ += static_cast<std::int64_t>(chunk);
        const std::int64_t end = audio_frames_ * time_base / audio_rate;

        if (!write_timed_sample(writer_.get(), audio_stream_, sample.get(),
                                start, end - start)) {
            return fail(encoder_error::AudioFailed);
        }

        offset += chunk;
    }

    return true;
}

bool windows_encoder::finish() {
    if (cancelled_ || finished_ || !writer_) {
        return fail(encoder_error::FinishFailed);
    }

    if (!com_ready()) {
        return fail(encoder_error::FinishFailed);
    }

    const HRESULT finalized = writer_->Finalize();

    release_output();
    finished_ = true;

    if (FAILED(finalized) || error_ != encoder_error::None) {
        fail(encoder_error::FinishFailed);
        platform::file::remove(path_);
        return false;
    }

    return true;
}

void windows_encoder::cancel() {
    if (cancelled_ || finished_) {
        return;
    }

    cancelled_ = true;
    release_output();

    if (!path_.empty()) {
        platform::file::remove(path_);
    }
}

bool windows_encoder::fail(encoder_error failure) {
    if (error_ == encoder_error::None) {
        error_ = failure;
    }

    return false;
}

bool windows_encoder::create_output() {
    const std::filesystem::path native = platform::file::native_path(path_);

    if (native.empty()) {
        return fail(encoder_error::OpenFailed);
    }

    if (FAILED(MFCreateFile(MF_ACCESSMODE_READWRITE,
                            MF_OPENMODE_DELETE_IF_EXIST, MF_FILEFLAGS_NONE,
                            native.c_str(), stream_.put()))) {
        return fail(encoder_error::OpenFailed);
    }

    com_ptr<IMFAttributes> attributes;

    if (FAILED(MFCreateAttributes(attributes.put(), 3))) {
        return fail(encoder_error::OpenFailed);
    }

    if (FAILED(attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE,
                                   MFTranscodeContainerType_MPEG4)) ||
        FAILED(
            attributes->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE))) {
        return fail(encoder_error::OpenFailed);
    }

    if (FAILED(MFCreateSinkWriterFromURL(nullptr, stream_.get(),
                                         attributes.get(), writer_.put()))) {
        return fail(encoder_error::OpenFailed);
    }

    if (!create_video_stream()) {
        return false;
    }

    if (!create_audio_stream()) {
        return false;
    }

    if (FAILED(writer_->BeginWriting())) {
        return fail(encoder_error::OpenFailed);
    }

    return true;
}

bool windows_encoder::create_video_stream() {
    com_ptr<IMFMediaType> output;

    if (FAILED(MFCreateMediaType(output.put()))) {
        return fail(encoder_error::OpenFailed);
    }

    fill_video_type(
        output.get(), MFVideoFormat_H264,
        {.width = width_, .height = height_, .frame_rate = frame_rate_});

    output->SetUINT32(MF_MT_AVG_BITRATE,
                      video_bitrate(width_, height_, frame_rate_));

    if (FAILED(writer_->AddStream(output.get(), &video_stream_))) {
        return fail(encoder_error::OpenFailed);
    }

    com_ptr<IMFMediaType> input;

    if (FAILED(MFCreateMediaType(input.put()))) {
        return fail(encoder_error::OpenFailed);
    }

    fill_video_type(
        input.get(), MFVideoFormat_RGB32,
        {.width = width_, .height = height_, .frame_rate = frame_rate_});

    input->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(width_) * 4u);

    if (FAILED(
            writer_->SetInputMediaType(video_stream_, input.get(), nullptr))) {
        return fail(encoder_error::OpenFailed);
    }

    video_ready_ = true;
    return true;
}

bool windows_encoder::create_audio_stream() {
    com_ptr<IMFMediaType> output;

    if (FAILED(MFCreateMediaType(output.put()))) {
        return fail(encoder_error::OpenFailed);
    }

    output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    output->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
    output->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, audio_bits_per_sample);
    output->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, audio_rate);
    output->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, audio_channels);

    output->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                      audio_aac_bytes_per_second);

    output->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0);
    output->SetUINT32(MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION, 0x29);

    if (FAILED(writer_->AddStream(output.get(), &audio_stream_))) {
        return fail(encoder_error::OpenFailed);
    }

    com_ptr<IMFMediaType> input;

    if (FAILED(MFCreateMediaType(input.put()))) {
        return fail(encoder_error::OpenFailed);
    }

    input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    input->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    input->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, audio_bits_per_sample);
    input->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, audio_rate);
    input->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, audio_channels);
    input->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, audio_block_alignment);

    input->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                     audio_pcm_bytes_per_second);

    if (FAILED(
            writer_->SetInputMediaType(audio_stream_, input.get(), nullptr))) {
        return fail(encoder_error::OpenFailed);
    }

    audio_ready_ = true;
    return true;
}

void windows_encoder::release_output() {
    writer_.reset();
    stream_.reset();
}
} // namespace

std::unique_ptr<platform_encoder> create_platform_encoder() {
    return std::make_unique<windows_encoder>();
}

bool platform_encoder_available() { return true; }
} // namespace manotete::engine::video::video_detail
