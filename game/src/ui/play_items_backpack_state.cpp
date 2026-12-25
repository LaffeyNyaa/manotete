#include "manotete/game/ui/play_items_backpack.h"

namespace manotete::game::ui {
struct play_items_backpack::impl {
    fade panel{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade give{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade detail{.current = 0.0F, .target = 0.0F, .speed = 4.0F};
    bool open = false;
    bool give_open = false;
    std::uint32_t selected = 0;
    std::uint32_t shown = 0;
    float strip_target = 0.0F;
    float strip_offset = 0.0F;
    float strip_velocity = 0.0F;
};

play_items_backpack::play_items_backpack() : impl_(std::make_unique<impl>()) {}

play_items_backpack::~play_items_backpack() = default;

bool &play_items_backpack::open() { return impl_->open; }

const bool &play_items_backpack::open() const { return impl_->open; }

fade &play_items_backpack::panel() { return impl_->panel; }

const fade &play_items_backpack::panel() const { return impl_->panel; }

bool &play_items_backpack::give_open() { return impl_->give_open; }

const bool &play_items_backpack::give_open() const { return impl_->give_open; }

fade &play_items_backpack::give() { return impl_->give; }

const fade &play_items_backpack::give() const { return impl_->give; }

std::uint32_t &play_items_backpack::selected() { return impl_->selected; }

const std::uint32_t &play_items_backpack::selected() const {
    return impl_->selected;
}

fade &play_items_backpack::detail() { return impl_->detail; }

const fade &play_items_backpack::detail() const { return impl_->detail; }

std::uint32_t &play_items_backpack::shown() { return impl_->shown; }

const std::uint32_t &play_items_backpack::shown() const { return impl_->shown; }

float &play_items_backpack::strip_target() { return impl_->strip_target; }

const float &play_items_backpack::strip_target() const {
    return impl_->strip_target;
}

float &play_items_backpack::strip_offset() { return impl_->strip_offset; }

const float &play_items_backpack::strip_offset() const {
    return impl_->strip_offset;
}

float &play_items_backpack::strip_velocity() { return impl_->strip_velocity; }

const float &play_items_backpack::strip_velocity() const {
    return impl_->strip_velocity;
}

void play_items_backpack::close() {
    impl_->open = false;
    impl_->give_open = false;
    impl_->selected = 0;
    impl_->detail.reset();
    impl_->shown = 0;
    impl_->strip_target = 0.0F;
    impl_->strip_offset = 0.0F;
    impl_->strip_velocity = 0.0F;
}

void play_items_backpack::close_give() { impl_->give_open = false; }
} // namespace manotete::game::ui
