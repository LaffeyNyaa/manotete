#include "manotete/engine/platform/zip_container_writer.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

// Keep miniz on its own MZ_ surface rather than the names it shares with zlib.
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>

#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/archive_format.h"
#include "manotete/engine/platform/zip_writer.h"

namespace manotete::engine::platform::archive::detail {
struct zip_container_writer::impl {
    explicit impl(const std::string &path) : writer(path) {
        if (!writer.valid()) {
            failure = "cannot create archive for writing";
            return;
        }

        mz_zip_zero_struct(&archive);
        archive.m_pWrite = &impl::write_callback;
        archive.m_pIO_opaque = this;

        opened = mz_zip_writer_init(&archive, 0) != MZ_FALSE;

        if (!opened) {
            failure = "initialize archive for writing";
        }
    }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    ~impl() {
        if (opened && !ended) {
            mz_zip_writer_end(&archive);
        }
    }

    bool add(const entry &item) {
        if (item.name.empty() || item.name.size() > max_name_bytes ||
            item.name.find('\0') != std::string::npos) {
            failure = "invalid archive entry name: " + item.name;
            return false;
        }

        if (static_cast<std::uint64_t>(item.bytes.size()) >= max_zip32) {
            failure = "entry exceeds 4 GiB, ZIP64 is unsupported: " + item.name;
            return false;
        }

        const mz_bool added = mz_zip_writer_add_mem(
            &archive, item.name.c_str(), item.bytes.data(), item.bytes.size(),
            MZ_DEFAULT_COMPRESSION);

        if (added == MZ_FALSE) {
            failure = exceeded ? "archive exceeds 4 GiB, ZIP64 is unsupported"
                               : "compress entry: " + item.name;

            return false;
        }

        return true;
    }

    bool finish() {
        if (exceeded || mz_zip_is_zip64(&archive) != MZ_FALSE) {
            failure = "archive exceeds 4 GiB, ZIP64 is unsupported";
            return false;
        }

        if (mz_zip_writer_finalize_archive(&archive) == MZ_FALSE) {
            failure = "write end of central directory";
            return false;
        }

        ended = mz_zip_writer_end(&archive) != MZ_FALSE;

        if (!ended) {
            failure = "close archive";
            return false;
        }

        if (!writer.finish()) {
            failure = "close archive";
            return false;
        }

        return true;
    }

    static std::size_t write_callback(void *opaque, mz_uint64 offset,
                                      const void *data, std::size_t size) {
        auto *self = static_cast<impl *>(opaque);

        if (offset != self->writer.position()) {
            return 0;
        }

        if (offset > max_zip32 || size > max_zip32 - offset) {
            self->exceeded = true;
            return 0;
        }

        if (!self->writer.write(data, size)) {
            return 0;
        }

        return size;
    }

    zip_writer writer;
    mz_zip_archive archive{};
    bool opened = false;
    bool ended = false;
    bool exceeded = false;
    std::string failure;
};

zip_container_writer::zip_container_writer(const std::string &path)
    : impl_(std::make_unique<impl>(path)) {}

zip_container_writer::~zip_container_writer() = default;

bool zip_container_writer::valid() const { return impl_->opened; }

const std::string &zip_container_writer::failure() const {
    return impl_->failure;
}

bool zip_container_writer::add(const archive::entry &item) {
    return impl_->add(item);
}

bool zip_container_writer::finish() { return impl_->finish(); }
} // namespace manotete::engine::platform::archive::detail
