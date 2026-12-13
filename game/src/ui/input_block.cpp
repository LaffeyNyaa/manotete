#include "manotete/game/ui/input_block.h"

#include <array>
#include <cstddef>
#include <memory>
#include <new>

#include "manotete/engine/ui/frame.h"

namespace manotete::game::ui {
namespace {
/** The largest guard state this file allocates; a request no larger than this
    takes a pool slot, so every slot can host any guard and the pool stays a
    plain array. */
constexpr std::size_t slot_bytes = 64;

/** One frame nests at most a guard per drawn region and its popups, which stays
    far under this depth; a deeper nesting still works by falling back to the
    heap, so the cap only bounds memory. */
constexpr std::size_t slot_count = 32;

struct guard_slot {
    alignas(std::max_align_t) std::array<std::byte, slot_bytes> storage{};
    bool busy = false;
};

/** Only one thread draws the interface, so these slots need no lock. They are
    static because the storage must outlive the guard's own heap block while the
    header keeps its single-TU pimpl and never names this type. */
std::array<guard_slot, slot_count> guard_slots;

guard_slot *guard_slot_of(void *pointer) {
    auto *address = static_cast<std::byte *>(pointer);

    for (guard_slot &slot : guard_slots) {
        if (slot.storage.data() == address) {
            return &slot;
        }
    }

    return nullptr;
}
} // namespace

struct input_block::impl {
    engine::ui::frame_state &frame;
    bool saved;

    explicit impl(engine::ui::frame_state &target)
        : frame(target), saved(target.interactive) {
        frame.interactive = false;
    }

    ~impl() { frame.interactive = saved; }

    static void *operator new(std::size_t size) {
        if (size <= slot_bytes) {
            for (guard_slot &slot : guard_slots) {
                if (!slot.busy) {
                    slot.busy = true;
                    return slot.storage.data();
                }
            }
        }

        return ::operator new(size);
    }

    static void operator delete(void *pointer) noexcept {
        guard_slot *slot = guard_slot_of(pointer);

        if (slot != nullptr) {
            slot->busy = false;
            return;
        }

        ::operator delete(pointer);
    }

    static void operator delete(void *pointer,
                                [[maybe_unused]] std::size_t size) noexcept {
        operator delete(pointer);
    }
};

input_block::input_block(engine::ui::frame_state &frame)
    : impl_(std::make_unique<impl>(frame)) {}

input_block::~input_block() = default;
} // namespace manotete::game::ui
