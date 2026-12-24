#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "manotete/game/ui/map_links.h"

namespace manotete::game::ui {
namespace {
int rounded(float value) { return static_cast<int>(std::lround(value)); }

/// A half-open integer interval on one axis.
struct span {
    int begin = 0;
    int end = 0;
};

/// A two-dp axis-aligned leg as a half-open integer rectangle.
struct leg_rect {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
    bool faint = false;
};

/// Turns an axis-aligned leg into its rectangle, or nothing if it is sloped.
/// @param from_x Count or index used by from x.
/// @param from_y Count or index used by from y.
/// @param to_x Count or index used by to x.
/// @param to_y Count or index used by to y.
/// @param faint True when the leg is drawn with reduced emphasis.
/// @return The requested value, or nullopt when none is available.
std::optional<leg_rect> leg_rectangle(int from_x, int from_y, int to_x,
                                      int to_y, bool faint) {
    if (from_y == to_y) {
        return leg_rect{
            .left = std::min(from_x, to_x),
            .top = from_y - 1,
            .right = std::max(from_x, to_x) + 1,
            .bottom = from_y + 1,
            .faint = faint,
        };
    }

    if (from_x == to_x) {
        return leg_rect{
            .left = from_x - 1,
            .top = std::min(from_y, to_y),
            .right = from_x + 1,
            .bottom = std::max(from_y, to_y) + 1,
            .faint = faint,
        };
    }

    return std::nullopt;
}

/// Merges overlapping or touching spans into a sorted disjoint union.
/// @param values Borrowed non-owning view of the caller's elements.
/// @return The resulting collection, empty when there is nothing to report.
/// @throws std::bad_alloc when allocating state or buffers.
std::vector<span> union_spans(std::vector<span> values) {
    std::ranges::sort(values, [](const span &a, const span &b) {
        return a.begin < b.begin || (a.begin == b.begin && a.end < b.end);
    });

    std::vector<span> result;

    for (const span &value : values) {
        if (!result.empty() && value.begin <= result.back().end) {
            result.back().end = std::max(result.back().end, value.end);
        } else {
            result.push_back(value);
        }
    }

    return result;
}

/// Removes every covered part of cut from the sorted disjoint base spans.
/// @param base Base progress or value before this stage is added.
/// @param cut Borrowed non-owning view of the caller's elements.
/// @return The resulting collection, empty when there is nothing to report.
/// @throws std::bad_alloc when allocating state or buffers.
std::vector<span> subtract_spans(std::span<const span> base,
                                 const std::vector<span> &cut) {
    std::vector<span> result;

    for (const span &value : base) {
        int begin = value.begin;

        for (const span &removed : cut) {
            if (removed.end <= begin) {
                continue;
            }

            if (removed.begin >= value.end) {
                break;
            }

            if (removed.begin > begin) {
                result.push_back({.begin = begin, .end = removed.begin});
            }

            begin = std::max(begin, removed.end);

            if (begin >= value.end) {
                break;
            }
        }

        if (begin < value.end) {
            result.push_back({.begin = begin, .end = value.end});
        }
    }

    return result;
}

using run_key = std::tuple<int, int, bool>;
using row_span = std::pair<int, int>;

/// Merges identical runs across consecutive rows into final rectangles.
struct map_link_raster_local {
    static std::vector<link_segment>
    merge_runs(const std::map<run_key, std::vector<row_span>> &grouped);
};

std::vector<link_segment> map_link_raster_local::merge_runs(
    const std::map<run_key, std::vector<row_span>> &grouped) {
    std::vector<link_segment> segments;

    for (const auto &[key, spans] : grouped) {
        std::vector<row_span> merged;

        for (const row_span &value : spans) {
            if (!merged.empty() && value.first <= merged.back().second + 1) {
                merged.back().second =
                    std::max(merged.back().second, value.second);
            } else {
                merged.push_back(value);
            }
        }

        for (const auto &[first, last] : merged) {
            segments.push_back({
                .left = std::get<0>(key),
                .top = first,
                .width = std::get<1>(key),
                .height = last - first + 1,
                .faint = std::get<2>(key),
            });
        }
    }

    return segments;
}
} // namespace

std::vector<link_segment>
build_segments(const std::vector<link_route> &routes) {
    std::vector<leg_rect> rects;
    std::vector<int> boundaries;

    rects.reserve(routes.size());
    boundaries.reserve(routes.size() * 2);

    for (const link_route &route : routes) {
        for (std::size_t i = 1; i < route.points.size(); ++i) {
            const std::optional<leg_rect> rect =
                leg_rectangle(rounded(route.points.at(i - 1).x),
                              rounded(route.points.at(i - 1).y),
                              rounded(route.points.at(i).x),
                              rounded(route.points.at(i).y), route.faint);

            if (!rect) {
                continue;
            }

            boundaries.push_back(rect->top);
            boundaries.push_back(rect->bottom);
            rects.push_back(*rect);
        }
    }

    if (rects.empty()) {
        return {};
    }

    std::ranges::sort(boundaries);

    boundaries.erase(std::ranges::unique(boundaries).begin(), boundaries.end());

    std::map<run_key, std::vector<row_span>> grouped;

    for (std::size_t i = 0; i + 1 < boundaries.size(); ++i) {
        const int first = boundaries.at(i);
        const int last = boundaries.at(i + 1);
        std::vector<span> solid;
        std::vector<span> faint;

        for (const leg_rect &rect : rects) {
            if (rect.top > first || rect.bottom < last) {
                continue;
            }

            const span value{.begin = rect.left, .end = rect.right};

            if (rect.faint) {
                faint.push_back(value);
            } else {
                solid.push_back(value);
            }
        }

        const std::vector<span> solid_runs = union_spans(std::move(solid));

        const std::vector<span> faint_runs =
            subtract_spans(union_spans(std::move(faint)), solid_runs);

        for (const span &value : solid_runs) {
            grouped[{value.begin, value.end - value.begin, false}].emplace_back(
                first, last - 1);
        }

        for (const span &value : faint_runs) {
            grouped[{value.begin, value.end - value.begin, true}].emplace_back(
                first, last - 1);
        }
    }

    return map_link_raster_local::merge_runs(grouped);
}
} // namespace manotete::game::ui
