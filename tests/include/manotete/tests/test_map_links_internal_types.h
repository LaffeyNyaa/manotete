#ifndef MANOTETE_TESTS_TEST_MAP_LINKS_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_MAP_LINKS_INTERNAL_TYPES_H

namespace manotete::tests::detail {
/// Where a fixture card sits on the map canvas. Bundled so two coordinates
/// cannot trade places at a call.
struct card_place {
    float x = 0.0F;
    float y = 0.0F;
    float width = 160.0F;
    float height = 96.0F;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_MAP_LINKS_INTERNAL_TYPES_H
