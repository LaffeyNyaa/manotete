#include "manotete/game/ui/play_menus.h"

#include <vector>

#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
struct play_menus::impl {
    std::vector<menu_option_row> menu_rows;
    menu_option_kind menus_kind = menu_option_kind::None;
    float menu_rows_width = 0.0F;
    fade menus{.current = 0.0F, .target = 0.0F, .speed = menu_fade_speed};
    bool move_menu_open = false;
    bool stand_menu_open = false;
    bool expression_menu_open = false;
    bool tone_menu_open = false;
    bool preset_menu_open = false;
    bool teleport_menu_open = false;
};

play_menus::play_menus() : impl_(std::make_unique<impl>()) {}

play_menus::~play_menus() = default;

std::vector<menu_option_row> &play_menus::menu_rows() {
    return impl_->menu_rows;
}

const std::vector<menu_option_row> &play_menus::menu_rows() const {
    return impl_->menu_rows;
}

menu_option_kind &play_menus::menus_kind() { return impl_->menus_kind; }

const menu_option_kind &play_menus::menus_kind() const {
    return impl_->menus_kind;
}

float &play_menus::menu_rows_width() { return impl_->menu_rows_width; }

const float &play_menus::menu_rows_width() const {
    return impl_->menu_rows_width;
}

fade &play_menus::menus() { return impl_->menus; }

const fade &play_menus::menus() const { return impl_->menus; }

bool &play_menus::move_menu_open() { return impl_->move_menu_open; }

const bool &play_menus::move_menu_open() const { return impl_->move_menu_open; }

bool &play_menus::stand_menu_open() { return impl_->stand_menu_open; }

const bool &play_menus::stand_menu_open() const {
    return impl_->stand_menu_open;
}

bool &play_menus::expression_menu_open() { return impl_->expression_menu_open; }

const bool &play_menus::expression_menu_open() const {
    return impl_->expression_menu_open;
}

bool &play_menus::tone_menu_open() { return impl_->tone_menu_open; }

const bool &play_menus::tone_menu_open() const { return impl_->tone_menu_open; }

bool &play_menus::preset_menu_open() { return impl_->preset_menu_open; }

const bool &play_menus::preset_menu_open() const {
    return impl_->preset_menu_open;
}

bool &play_menus::teleport_menu_open() { return impl_->teleport_menu_open; }

const bool &play_menus::teleport_menu_open() const {
    return impl_->teleport_menu_open;
}

void play_menus::close() {
    move_menu_open() = false;
    stand_menu_open() = false;
    expression_menu_open() = false;
    tone_menu_open() = false;
    preset_menu_open() = false;
    teleport_menu_open() = false;
}
} // namespace manotete::game::ui
