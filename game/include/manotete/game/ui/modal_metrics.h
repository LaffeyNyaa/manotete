#ifndef MANOTETE_GAME_UI_MODAL_METRICS_H
#define MANOTETE_GAME_UI_MODAL_METRICS_H

namespace manotete::game::ui {
/// The smallest band a centered modal keeps between its panel and every edge
/// of the window, so a dialog that outgrows it clamps to the
/// screen instead of being cut off by it.
inline constexpr float modal_margin = 16.0F;

/// The measurements a centered modal's list and footer depend on; bundled so
/// adjacent heights cannot trade places at a call site.
struct modal_layout_input {
    float viewport_height = 0.0F;
    float margin = 0.0F;

    /// Height outside the panel's content area: title, padding and stroke.
    float dialog_overhead = 0.0F;

    /// Content-space height outside the list: header, notice, gaps and footer.
    float fixed_body = 0.0F;

    float rows_height = 0.0F;
    float header_height = 0.0F;
    float footer_gap = 0.0F;
    float content_y = 0.0F;
    bool clamp_to_viewport = true;
};

/// Derived panel height, list box top and height, and footer top in the same
/// coordinate space as `content_y`.
struct modal_list_layout {
    float height = 0.0F;
    float list_height = 0.0F;
    float list_y = 0.0F;
    float footer_top = 0.0F;
};

/// Computes the panel height, clamped list height and footer edge shared by
/// the scrollable and fixed-body modals.
modal_list_layout list_layout(const modal_layout_input &input);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MODAL_METRICS_H
