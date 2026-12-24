#include "manotete/engine/platform/zip_writer.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <memory>
#include <string>

#include "manotete/engine/platform/file.h"

namespace manotete::engine::platform::archive::detail {
struct zip_writer::impl {
    explicit impl(const std::string &path)
        : stream(file::file_io::native_path(path), std::ios::binary) {}

    bool write(const void *data, std::size_t size) {
        stream.write(static_cast<const char *>(data),
                     static_cast<std::streamsize>(size));

        if (!stream.good()) {
            return false;
        }

        write_position += size;
        return true;
    }

    bool finish() {
        stream.close();
        return !stream.fail();
    }

    std::ofstream stream;
    std::uint64_t write_position = 0;
};

zip_writer::zip_writer(const std::string &path)
    : impl_(std::make_unique<impl>(path)) {}

zip_writer::~zip_writer() = default;

bool zip_writer::valid() const { return impl_->stream.good(); }

bool zip_writer::write(const void *data, std::size_t size) {
    return impl_->write(data, size);
}

std::uint64_t zip_writer::position() const { return impl_->write_position; }

bool zip_writer::finish() { return impl_->finish(); }
} // namespace manotete::engine::platform::archive::detail
