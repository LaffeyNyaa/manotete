#include "manotete/engine/media/ogg_encoder.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <vector>

#include <ogg/ogg.h>
#include <scope_guard.hpp>
#include <vorbis/codec.h>
#include <vorbis/vorbisenc.h>

namespace manotete::engine::media::detail {
struct ogg_encoder::impl {
    /// Brings up a stereo VBR encoder for this clip, throwing with the stage
    /// that refused.
    /// @throws std::runtime_error on failure.
    /// @throws std::bad_alloc when a container or string grows.
    impl(const stereo_clip &source, unsigned int serial);

    ~impl();

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    /// Emits the identification, comment and setup packets as leading pages.
    /// @throws std::runtime_error or std::bad_alloc on failure.
    void write_headers(std::vector<unsigned char> &output);

    /// Feeds the whole clip through the analyser, emitting pages as they fill.
    /// @throws std::runtime_error or std::bad_alloc on failure.
    void write_pcm(const stereo_clip &source,
                   std::vector<unsigned char> &output);

    /// Closes the analyser and emits the trailing pages.
    /// @throws std::runtime_error or std::bad_alloc on failure.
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
    /// @throws std::runtime_error on failure.
    void submit(std::span<const float> interleaved);

    /// Pumps finished blocks through the bitrate and the stream, emitting every
    /// page they fill.
    /// @throws std::runtime_error or std::bad_alloc on failure.
    void drain(std::vector<unsigned char> &output);

    /// Emits every buffered page, ending the current stream offset.
    /// @throws std::bad_alloc when a container or string grows.
    void flush_pages(std::vector<unsigned char> &output);

    /// Appends one finished page, header followed by body.
    static void append_page(std::vector<unsigned char> &output,
                            const ogg_page &page);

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

ogg_encoder::impl::impl(const stereo_clip &source, unsigned int serial) {
    // The guard unwinds what has been acquired when a later stage refuses; only
    // a complete setup hands the objects to the destructor.
    const auto unwind = sg::make_scope_guard([this] {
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

ogg_encoder::impl::~impl() { release(); }

void ogg_encoder::impl::release() {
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

void ogg_encoder::impl::submit(std::span<const float> interleaved) {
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

void ogg_encoder::impl::drain(std::vector<unsigned char> &output) {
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
                append_page(output, page);
            }
        }
    }
}

void ogg_encoder::impl::flush_pages(std::vector<unsigned char> &output) {
    ogg_page page;

    while (ogg_stream_flush(&stream, &page) != 0) {
        append_page(output, page);
    }
}

void ogg_encoder::impl::append_page(std::vector<unsigned char> &output,
                                    const ogg_page &page) {
    const std::span<const std::uint8_t> header{
        page.header, static_cast<std::size_t>(page.header_len)};

    const std::span<const std::uint8_t> body{
        page.body, static_cast<std::size_t>(page.body_len)};

    output.insert(output.end(), header.begin(), header.end());
    output.insert(output.end(), body.begin(), body.end());
}

void ogg_encoder::impl::write_headers(std::vector<unsigned char> &output) {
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

void ogg_encoder::impl::write_pcm(const stereo_clip &source,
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

void ogg_encoder::impl::finish(std::vector<unsigned char> &output) {
    if (vorbis_analysis_wrote(&dsp, 0) != 0) {
        throw std::runtime_error("ogg encoding failed");
    }

    drain(output);
    flush_pages(output);
}

ogg_encoder::ogg_encoder(const stereo_clip &source, unsigned int serial)
    : impl_(std::make_unique<impl>(source, serial)) {}

ogg_encoder::~ogg_encoder() = default;

void ogg_encoder::write_headers(std::vector<unsigned char> &output) {
    impl_->write_headers(output);
}

void ogg_encoder::write_pcm(const stereo_clip &source,
                            std::vector<unsigned char> &output) {
    impl_->write_pcm(source, output);
}

void ogg_encoder::finish(std::vector<unsigned char> &output) {
    impl_->finish(output);
}
} // namespace manotete::engine::media::detail
