#include "manotete/engine/platform/zip_container_reader.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// miniz declares zlib-compatible names unless told otherwise.
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/platform/archive_format.h"
#include "manotete/engine/platform/zip_reader.h"

namespace manotete::engine::platform::archive::detail {
struct zip_container_reader::impl {
    explicit impl(zip_reader &reader) : source(reader) {
        mz_zip_zero_struct(&archive);
        archive.m_pRead = &impl::read_callback;
        archive.m_pIO_opaque = &source;
        mz_zip_reader_init(&archive, source.size(), 0);
    }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    ~impl() {
        if (valid()) {
            mz_zip_reader_end(&archive);
        }
    }

    [[nodiscard]] bool valid() const {
        return archive.m_zip_mode != MZ_ZIP_MODE_INVALID;
    }

    [[nodiscard]] std::uint64_t archive_size() const { return source.size(); }

    [[nodiscard]] std::uint32_t count() {
        return static_cast<std::uint32_t>(
            mz_zip_reader_get_num_files(&archive));
    }

    bool stat(std::uint32_t index, entry_record &out) {
        mz_zip_archive_file_stat file_stat{};

        if (mz_zip_reader_file_stat(&archive, static_cast<mz_uint>(index),
                                    &file_stat) == MZ_FALSE) {
            return false;
        }

        out.uncompressed_size = file_stat.m_uncomp_size;
        out.compressed_size = file_stat.m_comp_size;
        out.local_header_offset = file_stat.m_local_header_ofs;
        out.bit_flag = file_stat.m_bit_flag;
        out.method = file_stat.m_method;
        out.encrypted = file_stat.m_is_encrypted != MZ_FALSE;
        return true;
    }

    bool name(std::uint32_t index, std::string &out) {
        const mz_uint needed = mz_zip_reader_get_filename(
            &archive, static_cast<mz_uint>(index), nullptr, 0);

        if (needed <= 1) {
            return false;
        }

        out.assign(needed, '\0');

        if (mz_zip_reader_get_filename(&archive, static_cast<mz_uint>(index),
                                       out.data(), needed) != needed) {
            return false;
        }

        out.resize(needed - 1);
        return true;
    }

    bool local_header_matches(const entry_record &record,
                              std::string_view expected_name) {
        std::array<std::uint8_t, local_header_length> header{};

        if (record.local_header_offset > archive_size() ||
            archive_size() - record.local_header_offset < local_header_length) {
            return false;
        }

        if (mz_zip_read_archive_data(&archive, record.local_header_offset,
                                     header.data(),
                                     header.size()) != header.size()) {
            return false;
        }

        if (core::get_u32_le(header.data()) != local_header_signature) {
            return false;
        }

        const std::span<const std::uint8_t> header_view{header};

        const std::uint16_t flags =
            core::get_u16_le(header_view.subspan(6).data());

        const std::uint16_t method =
            core::get_u16_le(header_view.subspan(8).data());

        const auto name_length = static_cast<std::size_t>(
            core::get_u16_le(header_view.subspan(26).data()));

        const auto extra_length = static_cast<std::size_t>(
            core::get_u16_le(header_view.subspan(28).data()));

        const std::uint64_t name_offset =
            record.local_header_offset + local_header_length;

        const std::uint64_t data_offset =
            name_offset + name_length + extra_length;

        if ((flags & flag_encrypted) != 0 || method != record.method ||
            name_length != expected_name.size()) {
            return false;
        }

        if (data_offset > archive_size() ||
            record.compressed_size > archive_size() - data_offset) {
            return false;
        }

        std::string local_name(name_length, '\0');

        if (mz_zip_read_archive_data(&archive, name_offset, local_name.data(),
                                     name_length) != name_length) {
            return false;
        }

        return local_name == expected_name;
    }

    bool extract(const extract_request &request,
                 std::vector<std::uint8_t> &out) {
        out.clear();
        out.reserve(static_cast<std::size_t>(request.expected_size));
        extract_sink sink{.bytes = &out, .limit = request.expected_size};

        if (mz_zip_reader_extract_to_callback(
                &archive, static_cast<mz_uint>(request.index),
                &impl::append_callback, &sink, 0) == MZ_FALSE) {
            return false;
        }

        return out.size() == request.expected_size;
    }

    static std::size_t read_callback(void *opaque, mz_uint64 offset, void *data,
                                     std::size_t size) {
        auto *source = static_cast<zip_reader *>(opaque);

        if (offset > source->size() || size > source->size() - offset) {
            return 0;
        }

        if (!source->seek(offset) || !source->read(data, size)) {
            return 0;
        }

        return size;
    }

    static std::size_t append_callback(void *opaque, mz_uint64 offset,
                                       const void *data, std::size_t size) {
        auto *sink = static_cast<extract_sink *>(opaque);

        if (offset != sink->written || size > sink->limit - sink->written) {
            return 0;
        }

        const auto *first = static_cast<const std::uint8_t *>(data);
        const std::span<const std::uint8_t> window{first, size};

        sink->bytes->insert(sink->bytes->end(), window.begin(), window.end());

        sink->written += size;
        return size;
    }

    zip_reader &source;
    mz_zip_archive archive{};
};

zip_container_reader::zip_container_reader(zip_reader &source)
    : impl_(std::make_unique<impl>(source)) {}

zip_container_reader::~zip_container_reader() = default;

bool zip_container_reader::valid() const { return impl_->valid(); }

std::uint32_t zip_container_reader::count() { return impl_->count(); }

bool zip_container_reader::stat(std::uint32_t index, entry_record &out) {
    return impl_->stat(index, out);
}

bool zip_container_reader::name(std::uint32_t index, std::string &out) {
    return impl_->name(index, out);
}

bool zip_container_reader::local_header_matches(
    const entry_record &record, std::string_view expected_name) {
    return impl_->local_header_matches(record, expected_name);
}

bool zip_container_reader::extract(const extract_request &request,
                                   std::vector<std::uint8_t> &out) {
    return impl_->extract(request, out);
}
} // namespace manotete::engine::platform::archive::detail
