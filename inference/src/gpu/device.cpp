#include "manotete/inference/gpu/device.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "manotete/inference/gpu/backend.h"
#include "manotete/inference/gpu/cache.h"
#include "manotete/inference/gpu/kernel_cache.h"
#include "manotete/inference/gpu/shader.h"

namespace manotete::inference::gpu {
static_assert(sizeof(param_block) == 64,
              "params block must match the std140 shader layout");

namespace {
constexpr std::uint32_t max_binding_slot = 7;
} // namespace

struct device::impl {
    std::mutex mutex;
    std::vector<buffer> buffers;
    std::vector<std::size_t> arena_slots;
    std::vector<kernel> kernels;
    std::unordered_map<std::string_view, std::size_t> kernel_index;
    kernel_cache cache;
    std::vector<std::byte> scratch;
    std::size_t allocated_bytes = 0;
    std::size_t arena_bytes = 0;
    bool device_lost = false;
    bool prewarmed = false;
    backend_state state;

    void ensure_live() const;
    void note_failure();

    std::uint64_t fingerprint();

    kernel *kernel_get(std::string_view name);

    buffer *find_buffer(buffer_id id);

    buffer_id buffer_new(std::size_t bytes, buffer_kind kind, bool arena,
                         bool leased, std::uint32_t owner);

    std::byte *scratch_at(std::size_t bytes);
};

/// @throws std::runtime_error on failure.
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

std::byte *device::impl::scratch_at(std::size_t bytes) {
    if (scratch.size() < bytes) {
        scratch.resize(bytes);
    }

    return scratch.data();
}

std::uint64_t device::impl::fingerprint() {
    std::uint64_t value = 0xcbf29ce484222325ULL;

    value = hash(hash_input{
        .data = shader_cache_format.data(),
        .size = shader_cache_format.size(),
        .seed = value,
    });

    const std::size_t count = shader_count();

    for (std::size_t i = 0; i < count; ++i) {
        const shader *entry = shader_at(i);

        if (entry == nullptr) {
            continue;
        }

        value = hash(hash_input{
            .data = entry->name.data(),
            .size = entry->name.size(),
            .seed = value,
        });

        value = hash(hash_input{
            .data = entry->data,
            .size = entry->size,
            .seed = value,
        });
    }

    backend_ops.fingerprint(&state, &value);
    return value;
}

kernel *device::impl::kernel_get(std::string_view name) {
    const auto found = kernel_index.find(name);

    if (found != kernel_index.end()) {
        return &kernels.at(found->second);
    }

    const shader *entry_shader = find_shader(name);

    if (entry_shader == nullptr) {
        return nullptr;
    }

    void *backend_kernel = cache.import(state, name);
    const bool from_cache = backend_kernel != nullptr;

    if (backend_kernel == nullptr &&
        !backend_ops.kernel_compile(&state, entry_shader->data,
                                    entry_shader->size, &backend_kernel)) {
        return nullptr;
    }

    kernel &entry = kernels.emplace_back();
    entry.shader = entry_shader;
    entry.backend = backend_kernel;
    entry.from_cache = from_cache;
    kernel_index.emplace(entry.shader->name, kernels.size() - 1U);
    return &entry;
}

buffer *device::impl::find_buffer(buffer_id id) {
    if (id == 0 || static_cast<std::size_t>(id) > buffers.size()) {
        return nullptr;
    }

    buffer &entry = buffers.at(static_cast<std::size_t>(id) - 1U);
    return entry.alive ? &entry : nullptr;
}

buffer_id device::impl::buffer_new(std::size_t bytes, buffer_kind kind,
                                   bool arena, bool leased,
                                   std::uint32_t owner) {
    if (bytes == 0) {
        return 0;
    }

    const std::size_t aligned =
        (bytes + static_cast<std::size_t>(15)) & ~static_cast<std::size_t>(15);

    std::size_t slot = buffers.size();

    for (std::size_t index = 0; index < buffers.size(); ++index) {
        if (!buffers.at(index).alive) {
            slot = index;
            break;
        }
    }

    const bool appended = slot == buffers.size();

    if (appended) {
        buffers.emplace_back();
    } else {
        arena_slots.erase(std::ranges::remove(arena_slots, slot).begin(),
                          arena_slots.end());
    }

    buffer &entry = buffers.at(slot);
    std::memset(&entry, 0, sizeof(entry));
    entry.id = static_cast<buffer_id>(slot + 1U);
    entry.bytes = aligned;
    entry.weight = kind == buffer_kind::Weight;
    entry.arena = arena;
    entry.leased = leased;
    entry.alive = true;
    entry.owner = owner;

    if (!backend_ops.buffer_create(&state, &entry)) {
        entry.alive = false;
        entry.id = 0;

        if (appended) {
            buffers.pop_back();
        }

        return 0;
    }

    if (arena) {
        arena_slots.push_back(slot);
        arena_bytes += entry.bytes;
    }

    allocated_bytes += entry.bytes;
    return entry.id;
}

device::device() : impl_(std::make_unique<impl>()) {
    if (!backend_ops.create(&impl_->state)) {
        throw std::runtime_error("no inference device available");
    }

    impl_->cache.load(impl_->fingerprint());
}

device::~device() {
    std::scoped_lock lock(impl_->mutex);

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
    std::scoped_lock lock(impl_->mutex);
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
    const auto wanted = static_cast<std::uint32_t>(owner);

    std::scoped_lock lock(impl_->mutex);

    for (buffer &buffer : impl_->buffers) {
        if (!buffer.alive || buffer.owner != wanted) {
            continue;
        }

        backend_ops.buffer_destroy(&impl_->state, &buffer);
        buffer.alive = false;
        impl_->allocated_bytes -= buffer.bytes;

        if (buffer.arena) {
            impl_->arena_bytes -= buffer.bytes;
        }
    }

    impl_->arena_slots.erase(
        std::remove_if(impl_->arena_slots.begin(), impl_->arena_slots.end(),
                       [this](std::size_t slot) {
                           return !impl_->buffers.at(slot).alive;
                       }),
        impl_->arena_slots.end());
}

void device::destroy_buffer(buffer_id id) {
    std::scoped_lock lock(impl_->mutex);
    buffer *buffer = impl_->find_buffer(id);

    if (buffer == nullptr) {
        return;
    }

    backend_ops.buffer_destroy(&impl_->state, buffer);
    buffer->alive = false;
    impl_->allocated_bytes -= buffer->bytes;

    if (buffer->arena) {
        impl_->arena_bytes -= buffer->bytes;
    }
}

void device::buffer_upload(buffer_id id, std::span<const std::byte> data,
                           std::size_t offset) {
    std::scoped_lock lock(impl_->mutex);
    impl_->ensure_live();

    buffer *buffer = impl_->find_buffer(id);

    if (buffer == nullptr || data.empty() || offset % 4 != 0 ||
        offset > buffer->bytes || data.size() > buffer->bytes - offset) {
        throw std::invalid_argument("invalid buffer upload");
    }

    if (data.size() % 4 == 0) {
        if (!backend_ops.buffer_upload(&impl_->state, buffer, data, offset)) {
            impl_->note_failure();
            throw std::runtime_error("device upload failed");
        }

        return;
    }

    const std::size_t aligned = (data.size() + static_cast<std::size_t>(3)) &
                                ~static_cast<std::size_t>(3);

    std::byte *padded = impl_->scratch_at(aligned);
    std::memcpy(padded, data.data(), data.size());

    std::memset(std::next(padded, static_cast<std::ptrdiff_t>(data.size())), 0,
                aligned - data.size());

    if (!backend_ops.buffer_upload(&impl_->state, buffer,
                                   std::span{padded, aligned}, offset)) {
        impl_->note_failure();
        throw std::runtime_error("device upload failed");
    }
}

/// @throws std::invalid_argument or std::runtime_error on failure.
void device::buffer_download(buffer_id id, std::span<std::byte> data,
                             std::size_t offset) {
    std::scoped_lock lock(impl_->mutex);
    impl_->ensure_live();

    buffer *buffer = impl_->find_buffer(id);

    if (buffer == nullptr || data.empty() || offset % 4 != 0 ||
        offset > buffer->bytes || data.size() > buffer->bytes - offset) {
        throw std::invalid_argument("invalid buffer download");
    }

    const std::size_t aligned = (data.size() + static_cast<std::size_t>(3)) &
                                ~static_cast<std::size_t>(3);

    if (aligned == data.size()) {
        if (!backend_ops.buffer_download(&impl_->state, buffer, data, offset)) {
            impl_->note_failure();
            throw std::runtime_error("device download failed");
        }

        return;
    }

    std::byte *staged = impl_->scratch_at(aligned);

    if (!backend_ops.buffer_download(&impl_->state, buffer,
                                     std::span{staged, aligned}, offset)) {
        impl_->note_failure();
        throw std::runtime_error("device download failed");
    }

    std::memcpy(data.data(), staged, data.size());
}

/// @throws std::invalid_argument or std::runtime_error on failure.
buffer_id device::arena_alloc(std::size_t bytes, buffer_owner owner) {
    if (bytes == 0) {
        throw std::invalid_argument("empty device allocation");
    }

    std::scoped_lock lock(impl_->mutex);
    impl_->ensure_live();

    const auto wanted = static_cast<std::uint32_t>(owner);

    for (std::size_t slot : impl_->arena_slots) {
        buffer &buffer = impl_->buffers.at(slot);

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
    std::scoped_lock lock(impl_->mutex);

    const auto wanted = static_cast<std::uint32_t>(owner);

    for (std::size_t slot : impl_->arena_slots) {
        buffer &buffer = impl_->buffers.at(slot);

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

    std::scoped_lock lock(impl_->mutex);
    impl_->ensure_live();

    kernel *entry = impl_->kernel_get(kernel_name);

    if (entry == nullptr) {
        throw std::runtime_error("kernel unavailable");
    }

    if (bindings.size() > max_binding_slot) {
        throw std::invalid_argument("too many binding slots");
    }

    std::array<binding_ref, max_binding_slot> refs{};

    for (std::size_t i = 0; i < bindings.size(); ++i) {
        const binding &current = bindings.subspan(i, 1).front();

        if (current.slot < 1 || current.slot > max_binding_slot) {
            throw std::invalid_argument("invalid binding slot");
        }

        buffer *bound = impl_->find_buffer(current.buffer);

        if (bound == nullptr) {
            throw std::invalid_argument("invalid binding buffer");
        }

        for (std::size_t j = 0; j < i; ++j) {
            if (refs.at(j).slot == current.slot) {
                throw std::invalid_argument("duplicate binding slot");
            }
        }

        if (!backend_ops.supports_slot_alias) {
            for (std::size_t j = 0; j < i; ++j) {
                if (refs.at(j).buffer == bound) {
                    throw std::invalid_argument("aliased binding buffer");
                }
            }
        }

        refs.at(i).slot = current.slot;
        refs.at(i).buffer = bound;
    }

    if (!backend_ops.dispatch(&impl_->state, entry->backend, groups_x, groups_y,
                              groups_z, &params, refs.data(),
                              bindings.size())) {
        impl_->note_failure();
        throw std::runtime_error("dispatch failed");
    }
}

std::size_t device::allocated_bytes() const {
    std::scoped_lock lock(impl_->mutex);
    return impl_->allocated_bytes;
}

std::size_t device::arena_allocated_bytes() const {
    std::scoped_lock lock(impl_->mutex);
    return impl_->arena_bytes;
}

std::size_t device::adapter_total_bytes() const {
    std::scoped_lock lock(impl_->mutex);
    return backend_ops.adapter_total_bytes(&impl_->state);
}

bool device::shader_cache_pending() const {
    std::scoped_lock lock(impl_->mutex);
    return impl_->cache.pending();
}

bool device::lost() const {
    std::scoped_lock lock(impl_->mutex);
    return impl_->device_lost;
}

bool device::prewarm() {
    std::scoped_lock lock(impl_->mutex);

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

    impl_->cache.store(impl_->state, impl_->kernels, impl_->fingerprint());
    impl_->prewarmed = true;
    return true;
}
} // namespace manotete::inference::gpu
