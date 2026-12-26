#include "manotete/engine/platform/raw_zlib.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include <zlib.h>

namespace manotete::engine::platform::archive::detail {
namespace {
constexpr std::size_t raw_chunk = 16384;

/// zlib takes its input pointer without const, and the borrowed span is only
/// read, so the pointer crosses this seam as a cast rather than a copy.
Bytef *writable_input(core::const_byte_span source) {
    return std::bit_cast<Bytef *>(std::bit_cast<std::uintptr_t>(source.data()));
}
} // namespace

struct raw_zlib::impl {
    impl() = default;

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    ~impl() {
        if (!started) {
            return;
        }

        if (deflating) {
            deflateEnd(&stream);
        } else {
            inflateEnd(&stream);
        }
    }

    bool start_inflate(core::const_byte_span source) {
        if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
            return false;
        }

        started = true;
        attach(source);
        return true;
    }

    bool start_deflate(core::const_byte_span source) {
        if (deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8,
                         Z_DEFAULT_STRATEGY) != Z_OK) {
            return false;
        }

        deflating = true;
        started = true;
        attach(source);
        return true;
    }

    int step(int flush, std::size_t &produced_bytes) {
        stream.next_out = chunk.data();
        stream.avail_out = static_cast<uInt>(chunk.size());

        const int status =
            deflating ? deflate(&stream, flush) : inflate(&stream, flush);

        produced_bytes = chunk.size() - stream.avail_out;
        return status;
    }

    void attach(core::const_byte_span source) {
        stream.next_in = writable_input(source);
        stream.avail_in = static_cast<uInt>(source.size());
    }

    z_stream stream{};
    std::array<std::uint8_t, raw_chunk> chunk{};
    bool deflating = false;
    bool started = false;
};

raw_zlib::raw_zlib() : impl_(std::make_unique<impl>()) {}

raw_zlib::~raw_zlib() = default;

bool raw_zlib::start_inflate(core::const_byte_span source) {
    return impl_->start_inflate(source);
}

bool raw_zlib::start_deflate(core::const_byte_span source) {
    return impl_->start_deflate(source);
}

int raw_zlib::step(int flush, std::size_t &produced_bytes) {
    return impl_->step(flush, produced_bytes);
}

std::span<const std::uint8_t> raw_zlib::produced(std::size_t count) const {
    return {impl_->chunk.data(), count};
}

bool raw_zlib::wants_more_input() const {
    return impl_->stream.avail_in == 0 && impl_->stream.avail_out > 0;
}
} // namespace manotete::engine::platform::archive::detail
