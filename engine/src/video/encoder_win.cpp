#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <ranges>
#include <span>
#include <string>

#include "manotete/engine/video/platform_encoder.h"

#define NOMINMAX
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <windows.h>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/video/video_bitrate.h"

namespace manotete::engine::video::video_detail {
namespace {
/// Media Foundation sample times are 100 ns ticks.
constexpr std::int64_t time_base = 10'000'000;

constexpr int audio_rate = 48'000;
constexpr int audio_channels = 2;

constexpr int audio_bits_per_sample = 16;

constexpr std::uint32_t audio_pcm_bytes_per_second = 192'000;
constexpr std::uint32_t audio_aac_bytes_per_second = 16'000;
constexpr std::uint32_t audio_block_alignment = 4;

constexpr std::size_t audio_chunk_frames = 16'384;

template <typename type> struct com_ptr {
    com_ptr() = default;
    com_ptr(const com_ptr &) = delete;
    com_ptr &operator=(const com_ptr &) = delete;
    com_ptr(com_ptr &&) = delete;
    com_ptr &operator=(com_ptr &&) = delete;

    ~com_ptr() { reset(); }

    [[nodiscard]] type *get() const { return pointer; }

    type **put() {
        reset();
        return &pointer;
    }

    type *operator->() const { return pointer; }

    explicit operator bool() const { return pointer != nullptr; }

    void reset() {
        if (pointer != nullptr) {
            pointer->Release();
            pointer = nullptr;
        }
    }

    type *pointer = nullptr;
};

/// Media Foundation startup is process-wide, so its one-shot status lives in a
/// state class rather than a file-scope variable.
struct foundation_state {
    static foundation_state &instance() {
        static foundation_state state;
        return state;
    }

    bool ready() {
        std::call_once(start_flag, [this] {
            start_status = MFStartup(MF_VERSION, MFSTARTUP_FULL);
        });

        return SUCCEEDED(start_status);
    }

    std::once_flag start_flag;
    HRESULT start_status = E_FAIL;
};

/// Media Foundation needs COM on the calling thread, which is a worker thread
/// the game creates and the encoder does not own.
struct com_apartment {
    com_apartment() : result(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}

    ~com_apartment() {
        if (SUCCEEDED(result)) {
            CoUninitialize();
        }
    }

    com_apartment(const com_apartment &) = delete;
    com_apartment &operator=(const com_apartment &) = delete;
    com_apartment(com_apartment &&) = delete;
    com_apartment &operator=(com_apartment &&) = delete;

    [[nodiscard]] bool usable() const {
        return SUCCEEDED(result) || result == RPC_E_CHANGED_MODE;
    }

    /// result caches the CoInitializeEx outcome so the destructor runs
    /// CoUninitialize exactly when init succeeded; nothing else may reseat it.
    HRESULT result;
};

bool com_ready() {
    thread_local com_apartment apartment;
    return apartment.usable();
}

/// The frame geometry and rate an encoder negotiates into a media type.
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
    return SUCCEEDED(sample->SetSampleTime(start)) &&
           SUCCEEDED(sample->SetSampleDuration(duration)) &&
           SUCCEEDED(writer->WriteSample(stream, sample));
}

struct windows_encoder final : public platform_encoder {
    windows_encoder() = default;

    ~windows_encoder() override {
        if (!finished && !cancelled) {
            cancel();
        }
    }

    windows_encoder(const windows_encoder &) = delete;
    windows_encoder &operator=(const windows_encoder &) = delete;
    windows_encoder(windows_encoder &&) = delete;
    windows_encoder &operator=(windows_encoder &&) = delete;

    bool open(const encoder::config &settings) override;
    bool write_video(const std::uint8_t *rgba) override;
    bool write_audio(const std::int16_t *pcm, std::size_t frames) override;
    bool finish() override;
    void cancel() override;
    [[nodiscard]] encoder_error error() const override { return last_error; }

    bool fail(encoder_error failure);
    bool create_output();
    bool create_video_stream();
    bool create_audio_stream();
    void release_output();

    com_ptr<IMFSinkWriter> writer;
    com_ptr<IMFByteStream> stream;
    DWORD video_stream = 0;
    DWORD audio_stream = 0;
    encoder_error last_error = encoder_error::None;
    bool video_ready = false;
    bool audio_ready = false;
    bool finished = false;
    bool cancelled = false;
    int width = 0;
    int height = 0;
    int frame_rate = 0;
    std::int64_t frame_index = 0;
    std::int64_t audio_frames = 0;
    std::string path;
};

bool windows_encoder::open(const encoder::config &settings) {
    if (settings.path.empty() || settings.width <= 0 || settings.height <= 0 ||
        settings.frame_rate <= 0) {
        return fail(encoder_error::OpenFailed);
    }

    width = settings.width;
    height = settings.height;
    frame_rate = settings.frame_rate;
    path = settings.path;

    if (!com_ready() || !foundation_state::instance().ready()) {
        return fail(encoder_error::OpenFailed);
    }

    if (!create_output()) {
        release_output();
        platform::file::remove(path);
        return false;
    }

    return true;
}

bool windows_encoder::write_video(const std::uint8_t *rgba) {
    if (cancelled || finished || !video_ready || rgba == nullptr) {
        return fail(encoder_error::VideoFailed);
    }

    if (!com_ready()) {
        return fail(encoder_error::VideoFailed);
    }

    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);

    const auto byte_count = static_cast<DWORD>(pixel_count * 4U);

    com_ptr<IMFMediaBuffer> buffer;
    BYTE *destination = nullptr;

    if (!create_locked_buffer(buffer, byte_count, destination)) {
        return fail(encoder_error::VideoFailed);
    }

    const std::span<const std::uint8_t> source{rgba, pixel_count * 4};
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

    com_ptr<IMFSample> sample;

    if (!finish_sample(buffer, sample, byte_count)) {
        return fail(encoder_error::VideoFailed);
    }

    const std::int64_t timestamp = frame_index * time_base / frame_rate;
    const std::int64_t duration = time_base / frame_rate;

    if (!write_timed_sample(writer.get(), video_stream, sample.get(), timestamp,
                            duration)) {
        return fail(encoder_error::VideoFailed);
    }

    ++frame_index;
    return true;
}

bool windows_encoder::write_audio(const std::int16_t *pcm, std::size_t frames) {
    if (frames == 0) {
        return true;
    }

    if (cancelled || finished || !audio_ready || pcm == nullptr) {
        return fail(encoder_error::AudioFailed);
    }

    if (!com_ready()) {
        return fail(encoder_error::AudioFailed);
    }

    std::size_t offset = 0;
    const std::span<const std::int16_t> samples{pcm, frames};

    while (offset < frames) {
        const std::size_t chunk = std::min(frames - offset, audio_chunk_frames);

        const auto byte_count =
            static_cast<DWORD>(chunk * audio_channels * sizeof(std::int16_t));

        com_ptr<IMFMediaBuffer> buffer;
        BYTE *destination = nullptr;

        if (!create_locked_buffer(buffer, byte_count, destination)) {
            return fail(encoder_error::AudioFailed);
        }

        const std::span chunk_samples =
            samples.subspan(offset * audio_channels);

        std::memcpy(destination, chunk_samples.data(), byte_count);

        com_ptr<IMFSample> sample;

        if (!finish_sample(buffer, sample, byte_count)) {
            return fail(encoder_error::AudioFailed);
        }

        const std::int64_t start = audio_frames * time_base / audio_rate;
        audio_frames += static_cast<std::int64_t>(chunk);
        const std::int64_t end = audio_frames * time_base / audio_rate;

        if (!write_timed_sample(writer.get(), audio_stream, sample.get(), start,
                                end - start)) {
            return fail(encoder_error::AudioFailed);
        }

        offset += chunk;
    }

    return true;
}

bool windows_encoder::finish() {
    if (cancelled || finished || !writer) {
        return fail(encoder_error::FinishFailed);
    }

    if (!com_ready()) {
        return fail(encoder_error::FinishFailed);
    }

    const HRESULT finalized = writer->Finalize();

    release_output();
    finished = true;

    if (FAILED(finalized) || last_error != encoder_error::None) {
        fail(encoder_error::FinishFailed);
        platform::file::remove(path);
        return false;
    }

    return true;
}

void windows_encoder::cancel() {
    if (cancelled || finished) {
        return;
    }

    cancelled = true;
    release_output();

    if (!path.empty()) {
        platform::file::remove(path);
    }
}

bool windows_encoder::fail(encoder_error failure) {
    if (last_error == encoder_error::None) {
        last_error = failure;
    }

    return false;
}

bool windows_encoder::create_output() {
    const std::filesystem::path native = platform::file::native_path(path);

    if (native.empty()) {
        return fail(encoder_error::OpenFailed);
    }

    if (FAILED(MFCreateFile(MF_ACCESSMODE_READWRITE,
                            MF_OPENMODE_DELETE_IF_EXIST, MF_FILEFLAGS_NONE,
                            native.c_str(), stream.put()))) {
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

    if (FAILED(MFCreateSinkWriterFromURL(nullptr, stream.get(),
                                         attributes.get(), writer.put()))) {
        return fail(encoder_error::OpenFailed);
    }

    if (!create_video_stream()) {
        return false;
    }

    if (!create_audio_stream()) {
        return false;
    }

    if (FAILED(writer->BeginWriting())) {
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
        {.width = width, .height = height, .frame_rate = frame_rate});

    output->SetUINT32(
        MF_MT_AVG_BITRATE,
        static_cast<UINT32>(video_bitrate(
            {.width = width, .height = height, .frame_rate = frame_rate})));

    if (FAILED(writer->AddStream(output.get(), &video_stream))) {
        return fail(encoder_error::OpenFailed);
    }

    com_ptr<IMFMediaType> input;

    if (FAILED(MFCreateMediaType(input.put()))) {
        return fail(encoder_error::OpenFailed);
    }

    fill_video_type(
        input.get(), MFVideoFormat_RGB32,
        {.width = width, .height = height, .frame_rate = frame_rate});

    input->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(width) * 4U);

    if (FAILED(writer->SetInputMediaType(video_stream, input.get(), nullptr))) {
        return fail(encoder_error::OpenFailed);
    }

    video_ready = true;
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

    if (FAILED(writer->AddStream(output.get(), &audio_stream))) {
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

    if (FAILED(writer->SetInputMediaType(audio_stream, input.get(), nullptr))) {
        return fail(encoder_error::OpenFailed);
    }

    audio_ready = true;
    return true;
}

void windows_encoder::release_output() {
    writer.reset();
    stream.reset();
}
} // namespace

std::unique_ptr<platform_encoder> create_platform_encoder() {
    return std::make_unique<windows_encoder>();
}

bool platform_encoder_available() { return true; }
} // namespace manotete::engine::video::video_detail
