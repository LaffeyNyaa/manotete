#ifndef MANOTETE_GAME_UI_LINK_DETOUR_H
#define MANOTETE_GAME_UI_LINK_DETOUR_H

#include <cstddef>
#include <span>
#include <vector>

#include "manotete/game/ui/map_links.h"

namespace manotete::game::ui::detail {
/// The routing that bends a link around the cards it would cross, keeping every
/// endpoint port where it was; the caller decides when a same-row link may stay
/// straight.
struct link_detour {
    /// Appends an anchor, folding it into the previous leg when it continues
    /// the same straight run so two collinear segments never stay on the route.
    /// @param route Computed route carrying its anchors and cost.
    /// @param point Read-only link_anchor borrowed for the call.
    static void append_anchor(link_route &route, const link_anchor &point);

    /// Appends a detour path; the shared first anchor is already on the route.
    /// @param route Computed route carrying its anchors and cost.
    /// @param path Detour anchors in draw order.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void append_detour(link_route &route,
                              const std::vector<link_anchor> &path);

    /// Applies the early hop and moves the shared endpoint onto its side lane.
    /// @param route Computed route carrying its anchors and cost.
    /// @param original State before the operation, kept for rollback.
    /// @param i Count or index used by i.
    /// @param start Starting position or index, inclusive.
    /// @param end Ending position or index, exclusive where half-open.
    /// @param shift Scalar value in shift, in the units of the surrounding
    /// layout.
    /// @param hit Cards a segment crosses, used to compute detours.
    /// @param obstacles Boxes a route must clear.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool apply_hop(link_route &route, std::vector<link_anchor> &original,
                          std::size_t i, const link_anchor &start,
                          const link_anchor &end, float shift,
                          std::span<const link_card> hit,
                          const std::vector<link_card> &obstacles);

    /// Whether the bend shared with the next segment could be routed around.
    /// @param route Computed route carrying its anchors and cost.
    /// @param original State before the operation, kept for rollback.
    /// @param i Count or index used by i.
    /// @param start Starting position or index, inclusive.
    /// @param end Ending position or index, exclusive where half-open.
    /// @param hit Cards a segment crosses, used to compute detours.
    /// @param obstacles Boxes a route must clear.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool corner_route(link_route &route,
                             const std::vector<link_anchor> &original,
                             std::size_t i, const link_anchor &start,
                             const link_anchor &end,
                             std::span<const link_card> hit,
                             const std::vector<link_card> &obstacles);

    /// Detours only around cards actually hit, without changing the route
    /// ports.
    /// @param route Computed route carrying its anchors and cost.
    /// @param cards Laid-out link cards whose boxes are considered.
    /// @param from Starting position or state of the transition.
    /// @param to Ending position or state of the transition.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void avoid_cards(link_route &route,
                            const std::vector<link_card> &cards,
                            std::size_t from, std::size_t to);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_LINK_DETOUR_H
