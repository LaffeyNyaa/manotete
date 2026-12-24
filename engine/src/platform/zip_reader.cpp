#include "manotete/engine/platform/zip_reader.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <memory>
#include <string>

#include "manotete/engine/platform/file.h"

namespace manotete::engine::platform::archive::detail {
struct zip_reader::impl {
    explicit impl(const std::string &path)
        : stream(file::file_io::native_path(path), std::ios::binary) {
        if (!stream.good()) {
            return;
        }

        stream.seekg(0, std::ios::end);

        if (!stream.good()) {
            return;
        }

        const std::streampos end = stream.tellg();

        if (end < std::streampos(0)) {
            return;
        }

        file_size =
            static_cast<std::uint64_t>(static_cast<std::streamoff>(end));

        opened = true;
    }

    bool seek(std::uint64_t position) {
        if (position > file_size) {
            return false;
        }

        stream.clear();
        stream.seekg(static_cast<std::streamoff>(position), std::ios::beg);

        if (!stream.good()) {
            return false;
        }

        cursor = position;
        return true;
    }

    bool read(void *data, std::size_t count) {
        if (count > file_size - cursor) {
            return false;
        }

        stream.read(static_cast<char *>(data),
                    static_cast<std::streamsize>(count));

        if (stream.gcount() != static_cast<std::streamsize>(count)) {
            return false;
        }

        cursor += count;
        return true;
    }

    std::ifstream stream;
    std::uint64_t file_size = 0;
    std::uint64_t cursor = 0;
    bool opened = false;
};

zip_reader::zip_reader(const std::string &path)
    : impl_(std::make_unique<impl>(path)) {}

zip_reader::~zip_reader() = default;

bool zip_reader::valid() const { return impl_->opened; }

std::uint64_t zip_reader::size() const { return impl_->file_size; }

bool zip_reader::seek(std::uint64_t position) { return impl_->seek(position); }

bool zip_reader::read(void *data, std::size_t size) {
    return impl_->read(data, size);
}
} // namespace manotete::engine::platform::archive::detail
