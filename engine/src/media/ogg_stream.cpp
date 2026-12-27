#include "manotete/engine/media/ogg_stream.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <ogg/ogg.h>
#include <vorbis/codec.h>
#include <vorbis/vorbisfile.h>

#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {
namespace {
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
} // namespace

struct ogg_stream::impl {
    /// @throws std::runtime_error carrying `path` when it cannot be read or
    /// opened.
    explicit impl(const std::string &path)
        : source{
              .data = platform::file::file_io::read(path),
              .position = 0,
          } {
        if (source.data.empty() ||
            ov_open_callbacks(&source, &file, nullptr, 0,
                              ogg_memory_callbacks) != 0) {
            throw std::runtime_error("cannot open " + path);
        }
    }

    ~impl() { ov_clear(&file); }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    /// The first logical stream's format, or null when the file has none.
    [[nodiscard]] vorbis_info *info() { return ov_info(&file, -1); }

    ogg_memory_file source;

    /// file and source are one libvorbis handle pair wired at construction and
    /// cleared together in the destructor; no other code may reseat either.
    OggVorbis_File file{};
};

ogg_stream::ogg_stream(const std::string &path)
    : impl_(std::make_unique<impl>(path)) {}

ogg_stream::~ogg_stream() = default;

std::unique_ptr<ogg_stream> ogg_stream::open_or_null(const std::string &path) {
    try {
        return std::make_unique<ogg_stream>(path);
    } catch (const std::exception &) {
        return nullptr;
    }
}

int ogg_stream::channels() const {
    const vorbis_info *format = impl_->info();
    return format == nullptr ? 0 : format->channels;
}

int ogg_stream::sample_rate() const {
    const vorbis_info *format = impl_->info();
    return format == nullptr ? 0 : static_cast<int>(format->rate);
}

std::int64_t ogg_stream::frame_count() {
    return ov_pcm_total(&impl_->file, -1);
}

long ogg_stream::read(float **&planes, int frames) {
    int bitstream = 0;
    return ov_read_float(&impl_->file, &planes, frames, &bitstream);
}

bool ogg_stream::rewind() { return ov_pcm_seek(&impl_->file, 0) == 0; }
} // namespace manotete::engine::media
