#include "manotete/inference/gpu/kernel_cache.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/gpu/cache.h"

namespace manotete::inference::gpu {
namespace {
constexpr const char *meta_name = "kernels.meta";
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

    char expected[64];

    (void)std::snprintf(expected, sizeof(expected), "%s %016llx\n",
                        shader_cache_format,
                        static_cast<unsigned long long>(fingerprint));

    const std::size_t expected_size = std::strlen(expected);

    impl_->valid = meta.size() == expected_size &&
                   std::memcmp(meta.data(), expected, expected_size) == 0;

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

            const std::unique_ptr<unsigned char[]> blob(
                static_cast<unsigned char *>(exported));

            char file_name[192];

            (void)std::snprintf(file_name, sizeof(file_name), "k_%.*s.bin",
                                static_cast<int>(entry.shader->name.size()),
                                entry.shader->name.data());

            const std::string path = cache_join(impl_->directory, file_name);

            const std::size_t total = sizeof(kernel_blob) + blob_size;
            std::vector<unsigned char> buffer(total);
            kernel_blob header;
            header.magic = blob_magic;
            header.version = blob_version;
            header.format = format;
            header.size = static_cast<std::uint32_t>(blob_size);
            std::memcpy(buffer.data(), &header, sizeof(header));
            std::memcpy(buffer.data() + sizeof(header), blob.get(), blob_size);
            cache_write(path, buffer.data(), total);
        }
    }

    char meta[64];

    (void)std::snprintf(meta, sizeof(meta), "%s %016llx\n", shader_cache_format,
                        static_cast<unsigned long long>(fingerprint));

    const std::string meta_path = cache_join(impl_->directory, meta_name);

    cache_write(meta_path, meta, std::strlen(meta));
}

void *kernel_cache::import(backend_state &state, std::string_view name) {
    if (impl_->directory.empty() || !impl_->valid ||
        backend_ops.kernel_binary_import == nullptr) {
        return nullptr;
    }

    char file_name[192];

    (void)std::snprintf(file_name, sizeof(file_name), "k_%.*s.bin",
                        static_cast<int>(name.size()), name.data());

    const std::string path = cache_join(impl_->directory, file_name);
    std::vector<std::uint8_t> data;
    void *kernel = nullptr;

    if (cache_read(path, data) && data.size() >= sizeof(kernel_blob)) {
        kernel_blob header{};

        std::memcpy(&header, data.data(), sizeof header);

        if (header.magic == blob_magic && header.version == blob_version &&
            header.size == data.size() - sizeof header) {
            backend_ops.kernel_binary_import(&state, header.format,
                                             data.data() + sizeof header,
                                             header.size, &kernel);
        }
    }

    return kernel;
}

bool kernel_cache::pending() const { return !impl_->valid; }
} // namespace manotete::inference::gpu
