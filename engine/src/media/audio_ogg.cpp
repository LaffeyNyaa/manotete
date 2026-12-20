#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <ogg/ogg.h>
#include <vorbis/codec.h>
#include <vorbis/vorbisenc.h>
#include <vorbis/vorbisfile.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_format.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {
namespace {
template <typename Cleanup> struct scope_guard {
    explicit scope_guard(Cleanup cleanup) : cleanup(std::move(cleanup)) {}

    ~scope_guard() { cleanup(); }

    scope_guard(const scope_guard &) = delete;
    scope_guard &operator=(const scope_guard &) = delete;
    scope_guard(scope_guard &&) = delete;
    scope_guard &operator=(scope_guard &&) = delete;

    Cleanup cleanup;
};

/// One OGG file held in memory. libvorbisfile's filename entry points open the
/// path as narrow bytes, which cannot reach non-ASCII paths on Windows, so the
/// file is read through the platform layer and decoded from these callbacks.
struct ogg_memory_file {
    std::vector<std::uint8_t> data;
    std::size_t position = 0;
};

std::size_t read_ogg_memory(void *destination, std::size_t size,
                            std::size_t count, void *source) {
    auto &file = *static_cast<ogg_memory_file *>(source);
    const std::size_t requested = size * count;

    const std::size_t available =
        file.position < file.data.size() ? file.data.size() - file.position : 0;

    const std::size_t read = std::min(requested, available);

    if (read > 0) {
        const std::span<const std::uint8_t> contents{file.data};

        const std::span<const std::uint8_t> rest =
            contents.subspan(file.position, read);

        std::memcpy(destination, rest.data(), read);
        file.position += read;
    }

    return read;
}

/// Signature is pinned by ov_callbacks' seek member: libvorbis calls this
/// through a C function pointer, so the parameter pair cannot be bundled.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
int seek_ogg_memory(void *source, ogg_int64_t offset, int whence) {
    auto &file = *static_cast<ogg_memory_file *>(source);

    ogg_int64_t target = 0;

    switch (whence) {
    case SEEK_SET:
        target = offset;
        break;

    case SEEK_CUR:
        target = static_cast<ogg_int64_t>(file.position) + offset;
        break;

    case SEEK_END:
        target = static_cast<ogg_int64_t>(file.data.size()) + offset;
        break;

    default:
        return -1;
    }

    if (target < 0 || std::cmp_greater(target, file.data.size())) {
        return -1;
    }

    file.position = static_cast<std::size_t>(target);
    return 0;
}

int close_ogg_memory([[maybe_unused]] void *source) { return 0; }

long tell_ogg_memory(void *source) {
    return static_cast<long>(static_cast<ogg_memory_file *>(source)->position);
}

constexpr ov_callbacks ogg_memory_callbacks = {
    .read_func = read_ogg_memory,
    .seek_func = seek_ogg_memory,
    .close_func = close_ogg_memory,
    .tell_func = tell_ogg_memory,
};

/// Owns one decoded OGG file so the open, format lookup and close cannot drift
/// apart between the length query and the two decoders.
struct ogg_stream {
    /// Throws std::runtime_error carrying `path` when it cannot be read or
    /// opened.
    explicit ogg_stream(const std::string &path)
        : source{.data = platform::file::read(path), .position = 0} {
        if (source.data.empty() ||
            ov_open_callbacks(&source, &file, nullptr, 0,
                              ogg_memory_callbacks) != 0) {
            throw std::runtime_error("cannot open " + path);
        }
    }

    ~ogg_stream() { ov_clear(&file); }

    ogg_stream(const ogg_stream &) = delete;
    ogg_stream &operator=(const ogg_stream &) = delete;
    ogg_stream(ogg_stream &&) = delete;
    ogg_stream &operator=(ogg_stream &&) = delete;

    /// The first logical stream's format, or null when the file has none.
    vorbis_info *info() { return ov_info(&file, -1); }

    /// Length of the first logical stream in PCM frames, or -1 when unknown.
    ogg_int64_t frame_count() { return ov_pcm_total(&file, -1); }

    OggVorbis_File &handle() { return file; }

    ogg_memory_file source;

    /// file and source are one libvorbis handle pair wired at construction and
    /// cleared together in the destructor; no other code may reseat either.
    OggVorbis_File file{};
};

/// Opens a music file without throwing, for callers that treat an unreadable
/// track as a degraded state rather than an error.
std::unique_ptr<ogg_stream> try_open_ogg(const std::string &path) {
    try {
        return std::make_unique<ogg_stream>(path);
    } catch (const std::exception &) {
        return nullptr;
    }
}

struct ogg_stream_info {
    int rate = 0;
    std::size_t frames = 0;
};

/// One decoded stereo block's channel planes; bundled so a consumer can never
/// receive the two same-typed plane pointers swapped.
struct ogg_planes {
    const float *left = nullptr;
    const float *right = nullptr;
};

constexpr std::size_t max_ogg_reserve_frames = 1U << 23U;

template <typename Consumer>
ogg_stream_info read_ogg_stereo(const std::string &path,
                                std::size_t *reserve_frames,
                                Consumer &&consume) {
    Consumer sink = std::forward<Consumer>(consume);
    ogg_stream stream(path);

    vorbis_info *info = stream.info();

    if (info == nullptr || info->channels <= 0 || info->rate <= 0) {
        throw std::runtime_error("cannot read " + path);
    }

    const int rate = info->rate;
    const std::size_t right_channel = info->channels > 1 ? 1U : 0U;

    if (reserve_frames != nullptr) {
        const ogg_int64_t total = stream.frame_count();

        if (total > 0) {
            // An OGG header may declare any length; cap the upfront reservation
            // so a crafted file cannot force one huge allocation. A longer
            // track simply grows while it decodes.
            *reserve_frames = std::min(static_cast<std::size_t>(total),
                                       max_ogg_reserve_frames);
        }
    }

    std::size_t frames = 0;
    float **planes = nullptr;

    while (true) {
        int bitstream = 0;

        const long read =
            ov_read_float(&stream.handle(), &planes, 1024, &bitstream);

        if (read == 0) {
            break;
        }

        if (read < 0) {
            throw std::runtime_error("cannot decode " + path);
        }

        const auto count = static_cast<std::size_t>(read);

        const std::span<float *> rows{planes,
                                      static_cast<std::size_t>(info->channels)};

        sink(
            ogg_planes{
                .left = rows.front(),
                .right = rows.subspan(right_channel, 1).front(),
            },
            count);

        frames += count;
    }

    if (frames == 0U) {
        throw std::runtime_error("cannot decode " + path);
    }

    return ogg_stream_info{.rate = rate, .frames = frames};
}
} // namespace

stereo_clip decode_ogg_stereo(const std::string &path, int sample_rate) {
    std::size_t reserve_frames = 0U;
    std::vector<float> samples;

    const ogg_stream_info stream = read_ogg_stereo(
        path, &reserve_frames,
        [&](const ogg_planes &planes, std::size_t count) {
            if (reserve_frames > 0U &&
                samples.capacity() < reserve_frames * 2U) {
                samples.reserve(reserve_frames * 2U);
            }

            const std::size_t start = samples.size();

            samples.resize(start + (count * 2U));

            const std::span<const float> left{planes.left, count};
            const std::span<const float> right{planes.right, count};

            for (std::size_t frame = 0; frame < count; ++frame) {
                samples.at(start + (frame * 2U)) =
                    left.subspan(frame, 1).front();

                samples.at(start + (frame * 2U) + 1U) =
                    right.subspan(frame, 1).front();
            }
        });

    if (sample_rate > 0 && stream.rate != sample_rate) {
        samples = audio_detail::resample_interleaved(samples, 2U, stream.rate,
                                                     sample_rate);
    }

    stereo_clip result;
    result.samples = std::move(samples);
    result.sample_rate = sample_rate > 0 ? sample_rate : stream.rate;
    return result;
}

float ogg_loudness_gain(const std::string &path) {
    double sum = 0.0;
    std::size_t count = 0U;

    read_ogg_stereo(
        path, nullptr, [&](const ogg_planes &planes, std::size_t frames) {
            const std::span<const float> left{planes.left, frames};
            const std::span<const float> right{planes.right, frames};

            for (std::size_t frame = 0; frame < frames; ++frame) {
                const double left_value = left.subspan(frame, 1).front();
                const double right_value = right.subspan(frame, 1).front();
                sum += (left_value * left_value) + (right_value * right_value);
            }

            count += frames * 2U;
        });

    return audio_detail::gain_from_mean_square(sum /
                                               static_cast<double>(count));
}

double music_length_seconds(const std::string &path) {
    if (detect_audio_format(path) == audio_format::Mp3) {
        try {
            const stereo_clip clip = decode_mp3_stereo(path, 0);

            if (clip.sample_rate <= 0 || clip.frame_count() == 0U) {
                return 0.0;
            }

            return static_cast<double>(clip.frame_count()) /
                   static_cast<double>(clip.sample_rate);
        } catch (const std::exception &) {
            return 0.0;
        }
    }

    const std::unique_ptr<ogg_stream> stream = try_open_ogg(path);

    if (stream == nullptr) {
        return 0.0;
    }

    const vorbis_info *info = stream->info();

    if (info == nullptr || info->rate <= 0) {
        return 0.0;
    }

    const ogg_int64_t frames = stream->frame_count();

    if (frames <= 0) {
        return 0.0;
    }

    return static_cast<double>(frames) / static_cast<double>(info->rate);
}

namespace {
void append_ogg_page(std::vector<unsigned char> &output, const ogg_page &page) {
    const std::span<const std::uint8_t> header{
        page.header, static_cast<std::size_t>(page.header_len)};

    const std::span<const std::uint8_t> body{
        page.body, static_cast<std::size_t>(page.body_len)};

    output.insert(output.end(), header.begin(), header.end());
    output.insert(output.end(), body.begin(), body.end());
}

/// Owns the codec objects of one Ogg encode. They are members because both
/// libraries keep pointers into them, and each is released in the reverse order
/// it was brought up, so a stage that refuses cannot leak the earlier ones.
struct ogg_encoder {
    ogg_encoder(const ogg_encoder &) = delete;
    ogg_encoder &operator=(const ogg_encoder &) = delete;
    ogg_encoder(ogg_encoder &&) = delete;
    ogg_encoder &operator=(ogg_encoder &&) = delete;

    /// Brings up a stereo VBR encoder for this clip, throwing with the stage
    /// that refused.
    explicit ogg_encoder(const stereo_clip &source, unsigned int serial);

    ~ogg_encoder();

    /// Emits the identification, comment and setup packets as leading pages.
    void write_headers(std::vector<unsigned char> &output);

    /// Feeds the whole clip through the analyser, emitting pages as they fill.
    void write_pcm(const stereo_clip &source,
                   std::vector<unsigned char> &output);

    /// Closes the analyser and emits the trailing pages.
    void finish(std::vector<unsigned char> &output);

    /// How far the codec objects were brought up, so a failure unwinds exactly
    /// the stages that answer.
    enum class stage : std::uint8_t { None, Info, Comment, Dsp, Block, Stream };

    /// Records the furthest codec stage standing, so a throw partway through
    /// setup unwinds exactly the objects that answer.
    void advance_to(stage reached) { up_to = reached; }

    /// Releases every object still held; running it twice releases nothing.
    void release();

    /// Copies one run of interleaved source frames into the analyser buffer;
    /// the run is an even count so both channels stay whole.
    void submit(std::span<const float> interleaved);

    /// Pumps finished blocks through the bitrate and the stream, emitting every
    /// page they fill.
    void drain(std::vector<unsigned char> &output);

    /// Emits every buffered page, ending the current stream offset.
    void flush_pages(std::vector<unsigned char> &output);

    // Zeroed before the library fills them, so an early throw still hands
    // release() objects that were never brought up.
    // the five libvorbis/ogg objects are opened and cleared strictly in stage
    // order through advance_to()/release(); up_to records how far they got, so
    // no other method may touch them out of turn.
    vorbis_info info{};
    vorbis_comment comment{};
    vorbis_dsp_state dsp{};
    vorbis_block block{};
    ogg_stream_state stream{};

    stage up_to = stage::None;

    bool ready = false;
};

ogg_encoder::ogg_encoder(const stereo_clip &source, unsigned int serial) {
    // The guard unwinds what has been acquired when a later stage refuses; only
    // a complete setup hands the objects to the destructor.
    const scope_guard unwind([this] {
        if (!ready) {
            release();
        }
    });

    vorbis_info_init(&info);
    advance_to(stage::Info);

    if (vorbis_encode_init_vbr(&info, 2, source.sample_rate, 0.4F) != 0) {
        throw std::runtime_error("cannot configure the ogg encoder");
    }

    vorbis_comment_init(&comment);
    advance_to(stage::Comment);

    if (vorbis_analysis_init(&dsp, &info) != 0) {
        throw std::runtime_error("cannot initialize the ogg encoder");
    }

    advance_to(stage::Dsp);

    if (vorbis_block_init(&dsp, &block) != 0) {
        throw std::runtime_error("cannot initialize the ogg encoder");
    }

    advance_to(stage::Block);

    if (ogg_stream_init(&stream, static_cast<int>(serial)) != 0) {
        throw std::runtime_error("cannot initialize the ogg stream");
    }

    advance_to(stage::Stream);
    ready = true;
}

ogg_encoder::~ogg_encoder() { release(); }

void ogg_encoder::release() {
    const stage reached = up_to;
    up_to = stage::None;

    if (reached >= stage::Stream) {
        ogg_stream_clear(&stream);
    }

    if (reached >= stage::Block) {
        vorbis_block_clear(&block);
    }

    if (reached >= stage::Dsp) {
        vorbis_dsp_clear(&dsp);
    }

    if (reached >= stage::Comment) {
        vorbis_comment_clear(&comment);
    }

    if (reached >= stage::Info) {
        vorbis_info_clear(&info);
    }
}

void ogg_encoder::submit(std::span<const float> interleaved) {
    const std::size_t frames = interleaved.size() / 2U;

    float **rows = vorbis_analysis_buffer(&dsp, static_cast<int>(frames));

    if (rows == nullptr) {
        throw std::runtime_error("ogg encoding failed");
    }

    const std::span<float *> channels{rows, 2U};

    const std::span<float> left{channels.front(), frames};

    const std::span<float> right{channels.back(), frames};

    for (std::size_t frame = 0; frame < frames; ++frame) {
        const std::span<const float> pair = interleaved.subspan(frame * 2U, 2U);
        left.subspan(frame, 1).front() = pair.front();
        right.subspan(frame, 1).front() = pair.back();
    }
}

void ogg_encoder::drain(std::vector<unsigned char> &output) {
    ogg_page page;

    while (vorbis_analysis_blockout(&dsp, &block) == 1) {
        if (vorbis_analysis(&block, nullptr) != 0 ||
            vorbis_bitrate_addblock(&block) != 0) {
            throw std::runtime_error("ogg encoding failed");
        }

        ogg_packet packet;

        while (vorbis_bitrate_flushpacket(&dsp, &packet) != 0) {
            ogg_stream_packetin(&stream, &packet);

            while (ogg_stream_pageout(&stream, &page) != 0) {
                append_ogg_page(output, page);
            }
        }
    }
}

void ogg_encoder::flush_pages(std::vector<unsigned char> &output) {
    ogg_page page;

    while (ogg_stream_flush(&stream, &page) != 0) {
        append_ogg_page(output, page);
    }
}

void ogg_encoder::write_headers(std::vector<unsigned char> &output) {
    ogg_packet identification;
    ogg_packet comment_packet;
    ogg_packet setup;

    if (vorbis_analysis_headerout(&dsp, &comment, &identification,
                                  &comment_packet, &setup) != 0) {
        throw std::runtime_error("cannot write the ogg header");
    }

    ogg_stream_packetin(&stream, &identification);
    ogg_stream_packetin(&stream, &comment_packet);
    ogg_stream_packetin(&stream, &setup);

    flush_pages(output);
}

void ogg_encoder::write_pcm(const stereo_clip &source,
                            std::vector<unsigned char> &output) {
    const std::size_t frame_count = source.samples.size() / 2U;
    constexpr std::size_t block_frames = 1024U;

    const std::span<const float> samples{source.samples};

    for (std::size_t first_frame = 0; first_frame < frame_count;
         first_frame += block_frames) {
        const std::size_t remaining = frame_count - first_frame;

        const std::size_t frames = std::min(remaining, block_frames);

        submit(samples.subspan(first_frame * 2U, frames * 2U));

        if (vorbis_analysis_wrote(&dsp, static_cast<int>(frames)) != 0) {
            throw std::runtime_error("ogg encoding failed");
        }

        drain(output);
    }
}

void ogg_encoder::finish(std::vector<unsigned char> &output) {
    if (vorbis_analysis_wrote(&dsp, 0) != 0) {
        throw std::runtime_error("ogg encoding failed");
    }

    drain(output);
    flush_pages(output);
}
} // namespace

void encode_ogg(const std::string &path, const stereo_clip &source,
                unsigned int serial) {
    if (source.samples.empty() || source.sample_rate <= 0) {
        throw std::runtime_error("invalid ogg input");
    }

    ogg_encoder encoder(source, serial);

    std::vector<unsigned char> output;

    encoder.write_headers(output);
    encoder.write_pcm(source, output);
    encoder.finish(output);

    if (!platform::file::write(path, output.data(), output.size())) {
        throw std::runtime_error("failed to write " + path);
    }
}

void encode_ogg_mono(const std::string &path, const mono_pcm &source,
                     unsigned int serial) {
    if (source.samples.empty() || source.sample_rate <= 0) {
        throw std::runtime_error("invalid ogg input");
    }

    stereo_clip clip;
    clip.samples.resize(source.samples.size() * 2U);
    clip.sample_rate = source.sample_rate;

    for (std::size_t frame = 0; frame < source.samples.size(); ++frame) {
        const float value = source.samples.subspan(frame, 1U).front();
        clip.samples.at(frame * 2U) = value;
        clip.samples.at((frame * 2U) + 1U) = value;
    }

    encode_ogg(path, clip, serial);
}

namespace audio_detail {
void stream_ogg_music(const std::shared_ptr<music_ring> &stream,
                      const std::string &path) {
    const std::unique_ptr<ogg_stream> decoded = try_open_ogg(path);

    if (decoded == nullptr) {
        stream->failed.store(true, std::memory_order_release);
        stream->ended.store(true, std::memory_order_release);
        return;
    }

    vorbis_info *info = decoded->info();

    if (info == nullptr || info->channels <= 0 || info->rate <= 0) {
        stream->failed.store(true, std::memory_order_release);
        stream->ended.store(true, std::memory_order_release);
        return;
    }

    stream->sample_rate.store(info->rate, std::memory_order_release);

    const std::size_t right_channel = info->channels > 1 ? 1U : 0U;
    std::vector<float> interleaved;
    std::uint64_t write = 0U;
    float **planes = nullptr;

    while (!stream->cancel.load(std::memory_order_acquire)) {
        int bitstream = 0;

        const long read =
            ov_read_float(&decoded->handle(), &planes, 1024, &bitstream);

        if (read == 0) {
            if (stream->loop.load(std::memory_order_acquire)) {
                if (ov_pcm_seek(&decoded->handle(), 0) != 0) {
                    stream->failed.store(true, std::memory_order_release);
                    stream->ended.store(true, std::memory_order_release);
                    break;
                }

                continue;
            }

            stream->ended.store(true, std::memory_order_release);

            break;
        }

        if (read < 0) {
            stream->failed.store(true, std::memory_order_release);
            stream->ended.store(true, std::memory_order_release);
            break;
        }

        const auto count = static_cast<std::size_t>(read);

        const std::span<float *> rows{planes,
                                      static_cast<std::size_t>(info->channels)};

        const std::span<const float> left{rows.front(), count};

        const std::span<const float> right{
            rows.subspan(right_channel, 1).front(), count};

        interleaved.resize(count * 2U);

        for (std::size_t frame = 0; frame < count; ++frame) {
            interleaved.at(frame * 2U) = left.subspan(frame, 1).front();
            interleaved.at((frame * 2U) + 1U) = right.subspan(frame, 1).front();
        }

        write = write_music_frames(stream, interleaved, write);

        if (stream->cancel.load(std::memory_order_acquire)) {
            break;
        }
    }
}
} // namespace audio_detail
} // namespace manotete::engine::media
