#ifndef MANOTETE_GAME_UI_PLAY_MENUS_H
#define MANOTETE_GAME_UI_PLAY_MENUS_H
#include <vector>

#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
class play_menus {
  public:
    play_menus();
    ~play_menus();
    play_menus(const play_menus &) = delete;
    play_menus &operator=(const play_menus &) = delete;
    play_menus(play_menus &&) = delete;
    play_menus &operator=(play_menus &&) = delete;

    void close();

    std::vector<menu_option_row> &menu_rows();
    [[nodiscard]] const std::vector<menu_option_row> &menu_rows() const;
    menu_option_kind &menus_kind();
    [[nodiscard]] const menu_option_kind &menus_kind() const;
    float &menu_rows_width();
    [[nodiscard]] const float &menu_rows_width() const;
    fade &menus();
    [[nodiscard]] const fade &menus() const;
    bool &move_menu_open();
    [[nodiscard]] const bool &move_menu_open() const;
    bool &stand_menu_open();
    [[nodiscard]] const bool &stand_menu_open() const;
    bool &expression_menu_open();
    [[nodiscard]] const bool &expression_menu_open() const;
    bool &tone_menu_open();
    [[nodiscard]] const bool &tone_menu_open() const;
    bool &preset_menu_open();
    [[nodiscard]] const bool &preset_menu_open() const;
    bool &teleport_menu_open();
    [[nodiscard]] const bool &teleport_menu_open() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_MENUS_H
