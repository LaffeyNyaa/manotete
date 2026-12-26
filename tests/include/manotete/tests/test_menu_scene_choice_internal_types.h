#ifndef MANOTETE_TESTS_TEST_MENU_SCENE_CHOICE_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_MENU_SCENE_CHOICE_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::tests::detail {
/// A fixture player: its id and the scene it stands in, bundled so neither of
/// the two ints can land in the other's slot.
struct member_scene {
    std::uint32_t id = 0;
    int scene = 0;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_MENU_SCENE_CHOICE_INTERNAL_TYPES_H
