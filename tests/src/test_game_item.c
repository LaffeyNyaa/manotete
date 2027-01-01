#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/item/item.h"
#include "manotete/game/item/item_image.h"
#include "manotete/game/item/item_labels.h"
#include "manotete/tests/test_harness.h"

static void check_limits(void) {
    MANO_CHECK_EQ_UINT(256U, MANO_ITEM_MAX_ITEMS);
    MANO_CHECK_EQ_UINT(64U, MANO_ITEM_NAME_CAPACITY);
    MANO_CHECK_EQ_UINT(1024U, MANO_ITEM_DESCRIPTION_CAPACITY);
    MANO_CHECK_EQ_UINT(102400U, MANO_ITEM_IMAGE_LIMIT);
    MANO_CHECK_EQ_UINT(32U, MANO_ITEM_HASH_SIZE);
    MANO_CHECK_EQ_UINT(sizeof(mano_sha256_digest_t), MANO_ITEM_HASH_SIZE);
    MANO_CHECK(mano_item_prepare_image("", 0U, "out.webp", 8U) != MANO_OK);
}

static void check_locations_and_holding(void) {
    const mano_item_role_key_t role_key = {"role-1", 6U, "Alice", 5U};

    const mano_item_player_key_t player_key = {"uuid-1", 6U,     "nick",
                                               4U,       "Hero", 4U};

    const mano_item_holder_identity_t by_uuid = {"uuid-1", 6U, "nick",  4U,
                                                 "role-1", 6U, "Alice", 5U};

    const mano_item_holder_identity_t by_nick = {"",       0U, "nick", 4U,
                                                 "role-1", 6U, "Hero", 4U};

    mano_item_location_t scene = {0};
    mano_item_location_t role = {0};
    mano_item_location_t player = {0};

    MANO_REQUIRE(MANO_OK == mano_item_location_at_scene(&scene, 3));
    MANO_REQUIRE(MANO_OK == mano_item_location_at_role(&role, &role_key));
    MANO_REQUIRE(MANO_OK == mano_item_location_at_player(&player, &player_key));

    MANO_CHECK(mano_item_same_location(&scene, &scene));
    MANO_CHECK(!mano_item_same_location(&scene, &role));
    MANO_CHECK(mano_item_same_role_identity(&role, "role-1", 6U, "Alice", 5U));
    MANO_CHECK(!mano_item_same_role_identity(&role, "role-1", 6U, "Bob", 3U));

    MANO_CHECK(mano_item_same_player_identity(&player, "uuid-1", 6U, "nick", 4U,
                                              "Hero", 4U));

    MANO_CHECK(mano_item_held_by(&player, &by_uuid));
    MANO_CHECK(mano_item_held_by(&player, &by_nick));
    MANO_CHECK(mano_item_held_by(&role, &by_uuid));
    MANO_CHECK(!mano_item_held_by(&scene, &by_uuid));

    mano_item_definition_t items[3] = {0};
    items[0].where = player;
    items[1].where = scene;
    items[2].where = role;

    mano_item_index_list_t indices = {0};

    MANO_REQUIRE(MANO_OK ==
                 mano_item_held_indices(items, 3U, &by_uuid, &indices));

    MANO_CHECK_EQ_UINT(2U, indices.count);
    MANO_CHECK_EQ_UINT(0U, indices.items[0]);
    MANO_CHECK_EQ_UINT(2U, indices.items[1]);
    free(indices.items);

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID,
                      mano_item_held_indices(items, 3U, &by_uuid, NULL));

    mano_item_location_destroy(&scene);
    mano_item_location_destroy(&role);
    mano_item_location_destroy(&player);
}

static void check_image_and_labels(void) {
    const mano_text_result_t rel =
        mano_item_image_rel(mano_sha256_hash("item", 4U));

    MANO_REQUIRE(rel.status == MANO_OK);
    MANO_CHECK_EQ_UINT(79U, strlen(rel.text));
    MANO_CHECK(strncmp(rel.text, "item/item-", 10U) == 0);
    MANO_CHECK(strcmp(rel.text + strlen(rel.text) - 5U, ".webp") == 0);
    free(rel.text);

    // Labels read the process-wide locale; set it explicitly for this case.
    MANO_REQUIRE(MANO_OK ==
                 mano_locale_set_language(mano_locale_instance(), "en", 2U));

    mano_item_location_t scene = {0};
    MANO_REQUIRE(MANO_OK == mano_item_location_at_scene(&scene, 7));
    mano_text_result_t label = mano_item_location_text(&scene, "", 0U);
    MANO_REQUIRE(label.status == MANO_OK);
    MANO_CHECK_EQ_STR("Scene 7", label.text);
    free(label.text);
    label = mano_item_location_text(&scene, "Hall", 4U);
    MANO_REQUIRE(label.status == MANO_OK);
    MANO_CHECK_EQ_STR("Scene Hall", label.text);
    free(label.text);

    const mano_item_role_key_t role_key = {"role-1", 6U, "", 0U};
    mano_item_location_t role = {0};
    MANO_REQUIRE(MANO_OK == mano_item_location_at_role(&role, &role_key));
    label = mano_item_location_text(&role, "", 0U);
    MANO_REQUIRE(label.status == MANO_OK);
    MANO_CHECK_EQ_STR("role-1 (unique role)", label.text);
    free(label.text);

    mano_item_action_event_t event = {0};
    event.kind = MANO_ITEM_ACTION_SHOW;
    event.actor_name = "Hero";
    event.item_name = "Key";
    label = mano_item_event_text(&event);
    MANO_REQUIRE(label.status == MANO_OK);
    MANO_CHECK_EQ_STR("Hero showed Key.", label.text);
    free(label.text);

    event.kind = MANO_ITEM_ACTION_SEARCH;
    event.found = false;
    label = mano_item_event_text(&event);
    MANO_REQUIRE(label.status == MANO_OK);
    MANO_CHECK_EQ_STR("You found nothing.", label.text);
    free(label.text);

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID, mano_item_event_text(NULL).status);

    mano_item_location_destroy(&scene);
    mano_item_location_destroy(&role);
}

void mano_tests_game_item(void) {
    check_limits();
    check_locations_and_holding();
    check_image_and_labels();
}
