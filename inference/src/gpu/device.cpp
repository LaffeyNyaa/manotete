#include "mano/inference/gpu/device.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mano/inference/gpu/shader.h"

#include "mano/inference/gpu/backend.h"

namespace mano::inference::gpu {

static_assert(sizeof(param_block) == 64,
              "params block must match the std140 shader layout");

namespace {

constexpr const char *cache_format = "manoinf1";
constexpr const char *cache_meta_name = "kernels.meta";
constexpr std::uint32_t kernel_blob_magic = 0x4d414e4fu;
constexpr std::uint32_t kernel_blob_version = 1u;

struct kernel_blob {
    std::uint32_t magic;
    std::uint32_t version;
    std::uint32_t format;
    std::uint32_t size;
};

} // namespace

struct device::impl {
    std::mutex mutex;
    std::vector<buffer> buffers;
    std::vector<std::size_t> arena_slots;
    std::vector<kernel> kernels;
    std::vector<unsigned char> scratch;
    std::size_t allocated_bytes = 0;
    std::string cache_directory;
    bool shader_cache_pending = false;
    bool device_lost = false;
    bool prewarmed = false;
    backend_state state;

    void ensure_live() const;
    void note_failure();

    std::uint64_t fingerprint();

    bool cache_load();
    void cache_store();

    void *kernel_import(std::string_view name);
    kernel *kernel_get(std::string_view name);

    buffer *find_buffer(buffer_id id);

    buffer_id buffer_new(std::size_t bytes, buffer_kind kind, bool arena,
                         bool leased, std::uint32_t owner);

    unsigned char *scratch_at(std::size_t bytes);
};

void device::impl::ensure_live() const {
    if (device_lost) {
        throw std::runtime_error("inference device lost");
    }
}

void device::impl::note_failure() {
    if (backend_ops.device_lost != nullptr && backend_ops.device_lost(&state)) {
        device_lost = true;
    }
}

unsigned char *device::impl::scratch_at(std::size_t bytes) {
    if (scratch.size() < bytes) {
        scratch.resize(bytes);
    }

    return scratch.data();
}

std::uint64_t device::impl::fingerprint() {
    std::uint64_t value = 0xcbf29ce484222325ull;
    value = hash(cache_format, std::strlen(cache_format), value);
    const std::size_t count = shader_count();

    for (std::size_t i = 0; i < count; ++i) {
        const shader *entry = shader_at(i);

        if (entry == nullptr) {
            continue;
        }

        value = hash(entry->name.data(), entry->name.size(), value);
        value = hash(entry->data, entry->size, value);
    }

    backend_ops.fingerprint(&state, &value);
    return value;
}

bool device::impl::cache_load() {
    if (cache_directory.empty()) {
        return false;
    }

    const std::string meta_path = cache_join(cache_directory, cache_meta_name);

    std::vector<std::uint8_t> meta;

    if (!cache_read(meta_path, meta)) {
        return false;
    }

    char expected[64];

    std::snprintf(expected, sizeof(expected), "%s %016llx\n", cache_format,
                  static_cast<unsigned long long>(fingerprint()));

    const std::size_t expected_size = std::strlen(expected);

    return meta.size() == expected_size &&
           std::memcmp(meta.data(), expected, expected_size) == 0;
}

void device::impl::cache_store() {
    if (cache_directory.empty() || !cache_make_directory(cache_directory)) {
        return;
    }

    if (backend_ops.kernel_binary_export != nullptr) {
        for (const kernel &entry : kernels) {
            if (entry.from_cache) {
                continue;
            }

            void *blob = nullptr;
            std::size_t blob_size = 0;
            std::uint32_t format = 0;

            if (!backend_ops.kernel_binary_export(&state, entry.backend, &blob,
                                                  &blob_size, &format)) {
                continue;
            }

            char file_name[192];

            std::snprintf(file_name, sizeof(file_name), "k_%.*s.bin",
                          static_cast<int>(entry.shader->name.size()),
                          entry.shader->name.data());

            const std::string path = cache_join(cache_directory, file_name);

            const std::size_t total = sizeof(kernel_blob) + blob_size;
            std::vector<unsigned char> buffer(total);
            kernel_blob header;
            header.magic = kernel_blob_magic;
            header.version = kernel_blob_version;
            header.format = format;
            header.size = static_cast<std::uint32_t>(blob_size);
            std::memcpy(buffer.data(), &header, sizeof(header));
            std::memcpy(buffer.data() + sizeof(header), blob, blob_size);
            cache_write(path, buffer.data(), total);
            delete[] static_cast<unsigned char *>(blob);
        }
    }

    char meta[64];

    std::snprintf(meta, sizeof(meta), "%s %016llx\n", cache_format,
                  static_cast<unsigned long long>(fingerprint()));

    const std::string meta_path = cache_join(cache_directory, cache_meta_name);

    cache_write(meta_path, meta, std::strlen(meta));
}

void *device::impl::kernel_import(std::string_view name) {
    if (cache_directory.empty() || shader_cache_pending ||
        backend_ops.kernel_binary_import == nullptr) {
        return nullptr;
    }

    char file_name[192];

    std::snprintf(file_name, sizeof(file_name), "k_%.*s.bin",
                  static_cast<int>(name.size()), name.data());

    const std::string path = cache_join(cache_directory, file_name);
    std::vector<std::uint8_t> data;
    void *kernel = nullptr;

    if (cache_read(path, data) && data.size() >= sizeof(kernel_blob)) {
        const auto *header = reinterpret_cast<const kernel_blob *>(data.data());

        if (header->magic == kernel_blob_magic &&
            header->version == kernel_blob_version &&
            header->size == data.size() - sizeof(*header)) {
            backend_ops.kernel_binary_import(&state, header->format, header + 1,
                                             header->size, &kernel);
        }
    }

    return kernel;
}

kernel *device::impl::kernel_get(std::string_view name) {
    for (kernel &entry : kernels) {
        if (entry.shader->name == name) {
            return &entry;
        }
    }

    const shader *entry_shader = find_shader(name);

    if (entry_shader == nullptr) {
        return nullptr;
    }

    void *backend_kernel = kernel_import(name);
    const bool from_cache = backend_kernel != nullptr;

    if (backend_kernel == nullptr &&
        !backend_ops.kernel_compile(&state, entry_shader->name.data(),
                                    entry_shader->data, entry_shader->size,
                                    &backend_kernel)) {
        return nullptr;
    }

    kernel &entry = kernels.emplace_back();
    entry.shader = entry_shader;
    entry.backend = backend_kernel;
    entry.from_cache = from_cache;
    return &entry;
}

buffer *device::impl::find_buffer(buffer_id id) {
    if (id == 0 || static_cast<std::size_t>(id) > buffers.size()) {
        return nullptr;
    }

    buffer &entry = buffers[static_cast<std::size_t>(id) - 1u];
    return entry.alive ? &entry : nullptr;
}

buffer_id device::impl::buffer_new(std::size_t bytes, buffer_kind kind,
                                   bool arena, bool leased,
                                   std::uint32_t owner) {
    if (bytes == 0) {
        return 0;
    }

    buffer &buffer = buffers.emplace_back();
    std::memset(&buffer, 0, sizeof(buffer));
    buffer.id = static_cast<buffer_id>(buffers.size());

    buffer.bytes =
        (bytes + static_cast<std::size_t>(15)) & ~static_cast<std::size_t>(15);

    buffer.weight = kind == buffer_kind::Weight;
    buffer.arena = arena;
    buffer.leased = leased;
    buffer.alive = true;
    buffer.owner = owner;

    if (!backend_ops.buffer_create(&state, &buffer)) {
        buffers.pop_back();
        return 0;
    }

    if (arena) {
        arena_slots.push_back(buffers.size() - 1u);
    }

    allocated_bytes += buffer.bytes;
    return buffer.id;
}

device::device() : impl_(std::make_unique<impl>()) {
    if (!backend_ops.create(&impl_->state)) {
        throw std::runtime_error("no inference device available");
    }

    impl_->cache_directory = gpu::cache_directory();
    impl_->shader_cache_pending = !impl_->cache_load();
}

device::~device() {
    std::lock_guard<std::mutex> lock(impl_->mutex);

    for (buffer &buffer : impl_->buffers) {
        if (buffer.alive) {
            backend_ops.buffer_destroy(&impl_->state, &buffer);
        }
    }

    for (kernel &kernel : impl_->kernels) {
        backend_ops.kernel_destroy(&impl_->state, kernel.backend);
    }

    backend_ops.destroy(&impl_->state);
}

buffer_id device::create_buffer(std::size_t bytes, buffer_kind kind,
                                buffer_owner owner) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->ensure_live();

    const buffer_id id = impl_->buffer_new(bytes, kind, false, false,
                                           static_cast<std::uint32_t>(owner));

    if (id == 0) {
        impl_->note_failure();
        throw std::runtime_error("device buffer allocation failed");
    }

    return id;
}

void device::destroy_owned(buffer_owner owner) {
    const std::uint32_t wanted = static_cast<std::uint32_t>(owner);

    std::lock_guard<std::mutex> lock(impl_->mutex);

    for (buffer &buffer : impl_->buffers) {
        if (!buffer.alive || buffer.owner != wanted) {
            continue;
        }

        backend_ops.buffer_destroy(&impl_->state, &buffer);
        buffer.alive = false;
        impl_->allocated_bytes -= buffer.bytes;
    }

    impl_->arena_slots.erase(
        std::remove_if(
            impl_->arena_slots.begin(), impl_->arena_slots.end(),
            [this](std::size_t slot) { return !impl_->buffers[slot].alive; }),

        impl_->arena_slots.end());
}

void device::destroy_buffer(buffer_id id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    buffer *buffer = impl_->find_buffer(id);

    if (buffer == nullptr) {
        return;
    }

    backend_ops.buffer_destroy(&impl_->state, buffer);
    buffer->alive = false;
    impl_->allocated_bytes -= buffer->bytes;
}

void device::buffer_upload(buffer_id id, const void *data, std::size_t bytes,
                           std::size_t offset) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->ensure_live();

    buffer *buffer = impl_->find_buffer(id);

    if (buffer == nullptr || data == nullptr || bytes == 0 || offset % 4 != 0 ||
        offset > buffer->bytes || bytes > buffer->bytes - offset) {
        throw std::invalid_argument("invalid buffer upload");
    }

    if (bytes % 4 == 0) {
        if (!backend_ops.buffer_upload(&impl_->state, buffer, data, bytes,
                                       offset)) {
            impl_->note_failure();
            throw std::runtime_error("device upload failed");
        }

        return;
    }

    const std::size_t aligned =
        (bytes + static_cast<std::size_t>(3)) & ~static_cast<std::size_t>(3);

    unsigned char *padded = impl_->scratch_at(aligned);
    std::memcpy(padded, data, bytes);
    std::memset(padded + bytes, 0, aligned - bytes);

    if (!backend_ops.buffer_upload(&impl_->state, buffer, padded, aligned,
                                   offset)) {
        impl_->note_failure();
        throw std::runtime_error("device upload failed");
    }
}

void device::buffer_download(buffer_id id, void *data, std::size_t bytes,
                             std::size_t offset) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->ensure_live();

    buffer *buffer = impl_->find_buffer(id);

    if (buffer == nullptr || data == nullptr || bytes == 0 || offset % 4 != 0 ||
        offset > buffer->bytes || bytes > buffer->bytes - offset) {
        throw std::invalid_argument("invalid buffer download");
    }

    const std::size_t aligned =
        (bytes + static_cast<std::size_t>(3)) & ~static_cast<std::size_t>(3);

    if (aligned == bytes) {
        if (!backend_ops.buffer_download(&impl_->state, buffer, data, bytes,
                                         offset)) {
            impl_->note_failure();
            throw std::runtime_error("device download failed");
        }

        return;
    }

    unsigned char *staged = impl_->scratch_at(aligned);

    if (!backend_ops.buffer_download(&impl_->state, buffer, staged, aligned,
                                     offset)) {
        impl_->note_failure();
        throw std::runtime_error("device download failed");
    }

    std::memcpy(data, staged, bytes);
}

buffer_id device::arena_alloc(std::size_t bytes, buffer_owner owner) {
    if (bytes == 0) {
        throw std::invalid_argument("empty device allocation");
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->ensure_live();

    const std::uint32_t wanted = static_cast<std::uint32_t>(owner);

    for (std::size_t slot : impl_->arena_slots) {
        buffer &buffer = impl_->buffers[slot];

        if (buffer.alive && buffer.arena && !buffer.leased &&
            buffer.owner == wanted && buffer.bytes >= bytes) {
            buffer.leased = true;
            return buffer.id;
        }
    }

    const buffer_id id =
        impl_->buffer_new(bytes, buffer_kind::Storage, true, true, wanted);

    if (id == 0) {
        impl_->note_failure();
        throw std::runtime_error("device arena allocation failed");
    }

    return id;
}

void device::arena_reset(buffer_owner owner) {
    std::lock_guard<std::mutex> lock(impl_->mutex);

    const std::uint32_t wanted = static_cast<std::uint32_t>(owner);

    for (std::size_t slot : impl_->arena_slots) {
        buffer &buffer = impl_->buffers[slot];

        if (buffer.alive && buffer.arena && buffer.owner == wanted) {
            buffer.leased = false;
        }
    }
}

void device::dispatch(std::string_view kernel_name, std::uint32_t groups_x,
                      std::uint32_t groups_y, std::uint32_t groups_z,
                      const param_block &params,
                      std::span<const binding> bindings) {
    if (kernel_name.empty() || groups_x == 0 || groups_y == 0 ||
        groups_z == 0) {
        throw std::invalid_argument("invalid dispatch");
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->ensure_live();

    kernel *entry = impl_->kernel_get(kernel_name);

    if (entry == nullptr) {
        throw std::runtime_error("kernel unavailable");
    }

    std::vector<binding_ref> refs(bindings.size());

    for (std::size_t i = 0; i < bindings.size(); ++i) {
        if (bindings[i].slot < 1 || bindings[i].slot > 7) {
            throw std::invalid_argument("invalid binding slot");
        }

        buffer *bound = impl_->find_buffer(bindings[i].buffer);

        if (bound == nullptr) {
            throw std::invalid_argument("invalid binding buffer");
        }

        for (std::size_t j = 0; j < i; ++j) {
            if (refs[j].slot == bindings[i].slot) {
                throw std::invalid_argument("duplicate binding slot");
            }
        }

        if (!backend_ops.supports_slot_alias) {
            for (std::size_t j = 0; j < i; ++j) {
                if (refs[j].buffer == bound) {
                    throw std::invalid_argument("aliased binding buffer");
                }
            }
        }

        refs[i].slot = bindings[i].slot;
        refs[i].buffer = bound;
    }

    if (!backend_ops.dispatch(&impl_->state, entry->backend, groups_x, groups_y,
                              groups_z, &params, refs.data(), refs.size())) {
        impl_->note_failure();
        throw std::runtime_error("dispatch failed");
    }
}

std::size_t device::allocated_bytes() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->allocated_bytes;
}

std::size_t device::adapter_total_bytes() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return backend_ops.adapter_total_bytes(&impl_->state);
}

bool device::shader_cache_pending() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->shader_cache_pending;
}

bool device::lost() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->device_lost;
}

bool device::prewarm() {
    std::lock_guard<std::mutex> lock(impl_->mutex);

    if (impl_->device_lost) {
        return false;
    }

    if (impl_->prewarmed) {
        return true;
    }

    const std::size_t count = shader_count();

    for (std::size_t i = 0; i < count; ++i) {
        const shader *entry = shader_at(i);

        if (entry == nullptr || impl_->kernel_get(entry->name) == nullptr) {
            return false;
        }
    }

    impl_->cache_store();
    impl_->shader_cache_pending = false;
    impl_->prewarmed = true;
    return true;
}

} // namespace mano::inference::gpu
