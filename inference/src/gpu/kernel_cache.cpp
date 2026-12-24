#include "manotete/inference/gpu/kernel_cache.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/gpu/cache.h"
#include "manotete/inference/gpu/cache_store.h"

namespace manotete::inference::gpu {
namespace {
/// Name of the metadata file inside the cache directory; the view carries the
/// length along, so the join never measures the name again.
constexpr std::string_view meta_name = "kernels.meta";

constexpr std::uint32_t blob_magic = 0x4d414e4fU;
constexpr std::uint32_t blob_version = 1U;

/// Every header field is stored little-endian, independent of the host.
constexpr std::size_t blob_header_size = 16;

std::array<std::uint8_t, blob_header_size>
encode_blob_header(std::uint32_t format, std::uint32_t size) {
    const std::array<std::uint32_t, 4> fields{
        blob_magic,
        blob_version,
        format,
        size,
    };

    std::array<std::uint8_t, blob_header_size> bytes{};

    for (std::size_t field = 0; field < fields.size(); ++field) {
        for (std::size_t byte = 0; byte < 4; ++byte) {
            bytes.at((field * 4) + byte) = static_cast<std::uint8_t>(
                (fields.at(field) >> (byte * 8)) & 0xffU);
        }
    }

    return bytes;
}

std::uint32_t read_little_endian(std::span<const std::uint8_t> bytes) {
    return static_cast<std::uint32_t>(bytes.subspan(0, 1).front()) |
           (static_cast<std::uint32_t>(bytes.subspan(1, 1).front()) << 8U) |
           (static_cast<std::uint32_t>(bytes.subspan(2, 1).front()) << 16U) |
           (static_cast<std::uint32_t>(bytes.subspan(3, 1).front()) << 24U);
}
} // namespace

struct kernel_cache::impl {
    std::string directory;
    bool valid = false;
};

kernel_cache::kernel_cache() : impl_(std::make_unique<impl>()) {
    impl_->directory = cache_store::directory();
}

kernel_cache::~kernel_cache() = default;

bool kernel_cache::load(std::uint64_t fingerprint) {
    if (impl_->directory.empty()) {
        return false;
    }

    const std::string meta_path = cache_join(impl_->directory, meta_name);

    std::vector<std::uint8_t> meta;

    if (!cache_store::read(meta_path, meta)) {
        return false;
    }

    const std::string expected =
        std::format("{} {:016x}\n", shader_cache_format, fingerprint);

    impl_->valid =
        meta.size() == expected.size() &&
        std::memcmp(meta.data(), expected.data(), expected.size()) == 0;

    return impl_->valid;
}

void kernel_cache::store(backend_state &state, std::span<const kernel> kernels,
                         std::uint64_t fingerprint) {
    if (impl_->directory.empty() ||
        !cache_store::make_directory(impl_->directory)) {
        return;
    }

    bool stored = true;

    if (backend_ops.kernel_binary_export != nullptr) {
        for (const kernel &entry : kernels) {
            if (entry.from_cache) {
                continue;
            }

            void *exported = nullptr;
            std::size_t blob_size = 0;
            std::uint32_t format = 0;

            if (!backend_ops.kernel_binary_export(
                    &state, entry.backend, &exported, &blob_size, &format)) {
                continue;
            }

            // std::unique_ptr<unsigned char[]> is the owning array form here.
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays)
            const auto owned = std::unique_ptr<unsigned char[]>{
                static_cast<unsigned char *>(exported)};

            const std::span<const unsigned char> cells{owned.get(), blob_size};

            const std::vector<unsigned char> blob(cells.begin(), cells.end());

            const std::string file_name =
                std::format("k_{}.bin", entry.shader->name);

            const std::string path = cache_join(impl_->directory, file_name);

            const std::array<std::uint8_t, blob_header_size> header =
                encode_blob_header(format,
                                   static_cast<std::uint32_t>(blob_size));

            std::vector<unsigned char> buffer(blob_header_size + blob_size);
            std::memcpy(buffer.data(), header.data(), header.size());

            if (blob_size != 0) {
                std::memcpy(
                    std::next(buffer.data(),
                              static_cast<std::ptrdiff_t>(blob_header_size)),
                    blob.data(), blob_size);
            }

            if (!cache_store::write(path, buffer.data(), buffer.size())) {
                stored = false;
            }
        }
    }

    const std::string meta =
        std::format("{} {:016x}\n", shader_cache_format, fingerprint);

    const std::string meta_path = cache_join(impl_->directory, meta_name);

    if (stored && cache_store::write(meta_path, meta.data(), meta.size())) {
        impl_->valid = true;
    }
}

void *kernel_cache::import(backend_state &state, std::string_view name) {
    if (impl_->directory.empty() || !impl_->valid ||
        backend_ops.kernel_binary_import == nullptr) {
        return nullptr;
    }

    const std::string file_name = std::format("k_{}.bin", name);

    const std::string path = cache_join(impl_->directory, file_name);

    std::vector<std::uint8_t> data;
    void *kernel = nullptr;

    if (cache_store::read(path, data) && data.size() >= blob_header_size) {
        const std::span<const std::uint8_t> header{data};

        const std::uint32_t magic = read_little_endian(header.subspan(0, 4));
        const std::uint32_t version = read_little_endian(header.subspan(4, 4));
        const std::uint32_t format = read_little_endian(header.subspan(8, 4));
        const std::uint32_t size = read_little_endian(header.subspan(12, 4));

        if (magic == blob_magic && version == blob_version &&
            size == data.size() - blob_header_size) {
            backend_ops.kernel_binary_import(
                &state, format,
                std::next(data.data(),
                          static_cast<std::ptrdiff_t>(blob_header_size)),
                size, &kernel);
        }
    }

    return kernel;
}

bool kernel_cache::pending() const { return !impl_->valid; }
} // namespace manotete::inference::gpu
