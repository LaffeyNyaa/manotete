#include "manotete/game/ui/input_block.h"

#include <array>
#include <cstddef>
#include <memory>
#include <new>

#include "manotete/engine/ui/frame.h"

namespace manotete::game::ui {
struct input_block::impl {
    static constexpr std::size_t slot_bytes = 64;

    static constexpr std::size_t slot_count = 32;

    struct guard_slot {
        alignas(std::max_align_t) std::array<std::byte, slot_bytes> storage{};
        bool busy = false;
    };

    class guard_pool {
      public:
        static guard_pool &instance() {
            static guard_pool pool;
            return pool;
        }

        guard_pool(const guard_pool &) = delete;
        guard_pool &operator=(const guard_pool &) = delete;
        guard_pool(guard_pool &&) = delete;
        guard_pool &operator=(guard_pool &&) = delete;
        ~guard_pool() = default;

        guard_slot *acquire(std::size_t size) {
            if (size > slot_bytes) {
                return nullptr;
            }

            for (guard_slot &slot : slots) {
                if (!slot.busy) {
                    slot.busy = true;
                    return &slot;
                }
            }

            return nullptr;
        }

        bool release(void *pointer) {
            auto *address = static_cast<std::byte *>(pointer);

            for (guard_slot &slot : slots) {
                if (slot.storage.data() == address) {
                    slot.busy = false;
                    return true;
                }
            }

            return false;
        }

      private:
        guard_pool() = default;
        std::array<guard_slot, slot_count> slots;
    };

    engine::ui::frame *frame;
    bool saved;

    explicit impl(engine::ui::frame &target)
        : frame(&target), saved(target.focus().interactive()) {
        frame->focus().set_interactive(false);
    }

    ~impl() { frame->focus().set_interactive(saved); }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    static void *operator new(std::size_t size) {
        guard_slot *slot = guard_pool::instance().acquire(size);

        if (slot != nullptr) {
            return slot->storage.data();
        }

        return ::operator new(size);
    }

    static void operator delete(void *pointer) noexcept {
        if (guard_pool::instance().release(pointer)) {
            return;
        }

        ::operator delete(pointer);
    }

    static void operator delete(void *pointer,
                                [[maybe_unused]] std::size_t size) noexcept {
        operator delete(pointer);
    }
};

input_block::input_block(engine::ui::frame &frame)
    : impl_(std::make_unique<impl>(frame)) {
    static_assert(sizeof(impl) <= impl::slot_bytes,
                  "the guard pool slot must hold input_block::impl");
}

input_block::~input_block() = default;
} // namespace manotete::game::ui
