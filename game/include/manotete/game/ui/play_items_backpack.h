#ifndef MANOTETE_GAME_UI_PLAY_ITEMS_BACKPACK_H
#define MANOTETE_GAME_UI_PLAY_ITEMS_BACKPACK_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/item/item.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/play_items_backpack_helpers.h"

namespace manotete::game::play {
struct player;
struct room_driver;
} // namespace manotete::game::play

namespace manotete::game::ui {
/// The play screen's backpack: the panel's fade, the item the player selected,
/// the horizontal strip of held items and the Give target window stacked above
/// it, so one owner clears the whole layer without leaving a stale selection.
class play_items_backpack {
  public:
    struct detail_step {
        float delta = 0.0F;
        std::uint32_t target = 0;
    };

    play_items_backpack();
    ~play_items_backpack();
    play_items_backpack(const play_items_backpack &) = delete;
    play_items_backpack &operator=(const play_items_backpack &) = delete;
    play_items_backpack(play_items_backpack &&) = delete;
    play_items_backpack &operator=(play_items_backpack &&) = delete;

    bool &open();
    [[nodiscard]] const bool &open() const;

    fade &panel();
    [[nodiscard]] const fade &panel() const;

    bool &give_open();
    [[nodiscard]] const bool &give_open() const;

    fade &give();
    [[nodiscard]] const fade &give() const;

    /// The item id the strip has selected; zero selects the first held item on
    /// the next frame that draws the strip.
    std::uint32_t &selected();

    [[nodiscard]] const std::uint32_t &selected() const;

    /// The cross-fade the large picture, its name, its description and its
    /// actions swap under, so another selection fades the old item out before
    /// the new one fades in instead of cutting in place.
    fade &detail();

    [[nodiscard]] const fade &detail() const;

    /// The item id the detail pane paints; it trails `selected()` until the
    /// cross-fade reaches full transparency and swaps it.
    std::uint32_t &shown();

    [[nodiscard]] const std::uint32_t &shown() const;

    float &strip_target();
    [[nodiscard]] const float &strip_target() const;

    float &strip_offset();
    [[nodiscard]] const float &strip_offset() const;

    float &strip_velocity();
    [[nodiscard]] const float &strip_velocity() const;

    /// 0 closes the backpack so it fades out; the layer is drawn on its fade.
    void close();

    /// Closes only the Give target window, leaving the backpack open.
    void close_give();

    std::size_t resolve_selected(const std::vector<item::definition> &items,
                                 const std::vector<std::size_t> &held);

    std::size_t shown_slot(const std::vector<item::definition> &items,
                           const std::vector<std::size_t> &held,
                           std::size_t target);

    void advance_detail(const detail_step &step);

    void advance_strip(engine::ui::frame &frame, const engine::ui::rect &strip,
                       float content_width);

    void draw_backpack_detail(
        engine::ui::frame &frame, play::room_driver &driver,
        const item::definition &item,
        const play_items_backpack_helpers::item_picture &picture,
        const engine::ui::rect &pane, bool ready, float opacity);

    void draw_give_targets(engine::ui::frame &frame, play::room_driver &driver,
                           const engine::ui::rect &list,
                           const std::vector<const play::player *> &targets,
                           float rows_height, bool ready, float alpha);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_ITEMS_BACKPACK_H
