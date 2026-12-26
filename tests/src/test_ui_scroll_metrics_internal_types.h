#ifndef MANOTETE_TESTS_TEST_UI_SCROLL_METRICS_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_UI_SCROLL_METRICS_INTERNAL_TYPES_H

#include "manotete/engine/ui/types.h"

namespace manotete::tests::detail {
/// The scrollbar and the position it is parked at; bundled because a widened
/// widget id can convert to a float at the call site.
struct scroll_placement {
    manotete::engine::ui::widget_id id;
    float offset;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_UI_SCROLL_METRICS_INTERNAL_TYPES_H
