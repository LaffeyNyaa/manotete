#include "manotete/inference/ops/tensor.h"

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <new>
#include <span>

#include "manotete/inference/log_sink.h"

namespace manotete::inference::ops {
struct arena::impl {
    std::byte *data = nullptr;
    std::size_t capacity = 0;
    std::size_t used = 0;
};

arena::arena() : impl_(std::make_unique<impl>()) {}

arena::arena(std::span<std::byte> buffer) : impl_(std::make_unique<impl>()) {
    impl_->data = buffer.data();
    impl_->capacity = buffer.size();
}

arena::~arena() = default;

arena::arena(arena &&other) noexcept = default;
arena &arena::operator=(arena &&other) noexcept = default;

void *arena::alloc(std::size_t size) {
    impl &memory = *impl_;

    if (memory.data == nullptr) {
        log_sink::record(manotete_log_level::Error,
                         manotete_log_stage::ArenaOverflow,
                         static_cast<std::int64_t>(size),
                         static_cast<std::int64_t>(memory.used),
                         static_cast<std::int64_t>(memory.capacity));

        throw std::bad_alloc();
    }

    const std::size_t used = (memory.used + static_cast<std::size_t>(15)) &
                             ~static_cast<std::size_t>(15);

    if (used > memory.capacity || size > memory.capacity - used) {
        log_sink::record(
            manotete_log_level::Error, manotete_log_stage::ArenaOverflow,
            static_cast<std::int64_t>(size), static_cast<std::int64_t>(used),
            static_cast<std::int64_t>(memory.capacity));

        throw std::bad_alloc();
    }

    memory.used = used + size;

    return std::next(memory.data, static_cast<std::ptrdiff_t>(used));
}

void arena::reset() { impl_->used = 0; }

void arena::rewind(std::size_t used) { impl_->used = used; }

std::size_t arena::capacity() const { return impl_->capacity; }

std::size_t arena::used() const { return impl_->used; }
} // namespace manotete::inference::ops
