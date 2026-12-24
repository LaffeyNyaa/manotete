#ifndef MANOTETE_ENGINE_UI_RECT_H
#define MANOTETE_ENGINE_UI_RECT_H

namespace manotete::engine::ui {
struct point {
    float x = 0.0F;
    float y = 0.0F;
};

/// The four edges a box is narrowed by, bundled so a call cannot swap the
/// horizontal and vertical amounts by argument order.
struct edge_insets {
    float left = 0.0F;
    float top = 0.0F;
    float right = 0.0F;
    float bottom = 0.0F;
};

/// An axis-aligned box in logical coordinates, with pure geometry helpers.
struct rect {
    float x = 0.0F;
    float y = 0.0F;
    float w = 0.0F;
    float h = 0.0F;

    [[nodiscard]] float right() const noexcept;

    [[nodiscard]] float bottom() const noexcept;

    [[nodiscard]] float center_x() const noexcept;

    [[nodiscard]] float center_y() const noexcept;

    /// Whether a point lies within the half-open box.
    /// @param px Horizontal coordinate.
    /// @param py Vertical coordinate.
    /// @return True when the point is inside the box.
    [[nodiscard]] bool contains(float px, float py) const noexcept;

    /// @param at Point to test.
    /// @return True when the point is inside the box.
    [[nodiscard]] bool contains(const point &at) const noexcept;

    /// @return True when the box has no positive area.
    [[nodiscard]] bool empty() const noexcept;

    /// Shrinks every edge by the same amount.
    /// @param amount Inset in logical units.
    /// @return The narrowed box.
    [[nodiscard]] rect inset(float amount) const noexcept;

    /// Shrinks each edge by its own amount.
    /// @param amounts Edge-specific insets.
    /// @return The narrowed box.
    [[nodiscard]] rect inset(const edge_insets &amounts) const noexcept;

    /// Compatibility overload for callers that still spell the four edges out;
    /// forwards to the bundled form.
    /// @param left Left inset.
    /// @param top Top inset.
    /// @param right_amount Right inset.
    /// @param bottom_amount Bottom inset.
    /// @return The narrowed box.
    [[nodiscard]] rect inset(float left, float top, float right_amount,
                             float bottom_amount) const noexcept;

    /// @param dx Horizontal shift.
    /// @param dy Vertical shift.
    /// @return The shifted box.
    [[nodiscard]] rect offset(float dx, float dy) const noexcept;

    /// @param other Box to intersect with.
    /// @return The overlapping box, which may be empty.
    [[nodiscard]] rect intersect(const rect &other) const noexcept;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_RECT_H
