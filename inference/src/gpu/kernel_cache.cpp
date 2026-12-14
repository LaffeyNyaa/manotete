#include "manotete/inference/gpu/kernel_cache.h"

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

namespace manotete::inference::gpu {
namespace {
/** Name of the metadata file inside the cache directory; the view carries the
    length along, so the join never measures the name again. */
constexpr std::string_view meta_name = "kernels.meta";

constexpr std::uint32_t blob_magic = 0x4d414e4fu;
constexpr std::uint32_t blob_version = 1u;

struct kernel_blob {
    std::uint32_t magic;
    std::uint32_t version;
    std::uint32_t format;
    std::uint32_t size;
};
} // namespace

struct kernel_cache::impl {
    std::string directory;
    bool valid = false;
};

kernel_cache::kernel_cache() : impl_(std::make_unique<impl>()) {
    impl_->directory = cache_directory();
}

kernel_cache::~kernel_cache() = default;

bool kernel_cache::load(std::uint64_t fingerprint) {
    if (impl_->directory.empty()) {
        return false;
    }

    const std::string meta_path = cache_join(impl_->directory, meta_name);

    std::vector<std::uint8_t> meta;

    if (!cache_read(meta_path, meta)) {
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
    impl_->valid = true;

    if (impl_->directory.empty() || !cache_make_directory(impl_->directory)) {
        return;
    }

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

            const std::size_t total = sizeof(kernel_blob) + blob_size;
            std::vector<unsigned char> buffer(total);
            kernel_blob header{};
            header.magic = blob_magic;
            header.version = blob_version;
            header.format = format;
            header.size = static_cast<std::uint32_t>(blob_size);
            std::memcpy(buffer.data(), &header, sizeof(header));

            std::memcpy(std::next(buffer.data(),
                                  static_cast<std::ptrdiff_t>(sizeof(header))),
                        blob.data(), blob_size);

            cache_write(path, buffer.data(), total);
        }
    }

    const std::string meta =
        std::format("{} {:016x}\n", shader_cache_format, fingerprint);

    const std::string meta_path = cache_join(impl_->directory, meta_name);

    cache_write(meta_path, meta.data(), meta.size());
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

    if (cache_read(path, data) && data.size() >= sizeof(kernel_blob)) {
        kernel_blob header{};

        std::memcpy(&header, data.data(), sizeof header);

        if (header.magic == blob_magic && header.version == blob_version &&
            header.size == data.size() - sizeof header) {
            backend_ops.kernel_binary_import(
                &state, header.format,
                std::next(data.data(),
                          static_cast<std::ptrdiff_t>(sizeof header)),
                header.size, &kernel);
        }
    }

    return kernel;
}

bool kernel_cache::pending() const { return !impl_->valid; }
} // namespace manotete::inference::gpu
