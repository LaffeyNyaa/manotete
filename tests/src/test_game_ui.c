#include <math.h>
#include <stddef.h>

#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/form.h"
#include "manotete/tests/test_harness.h"

static void check_measure_grid(void) {
    const mano_card_grid_style_t style = MANO_DEFAULT_CARD_GRID_STYLE;

    const mano_card_grid_layout_t empty = mano_cards_measure_grid(
        (mano_rect_t){0.0F, 0.0F, 568.0F, 0.0F}, 0U, false, &style);

    MANO_CHECK_EQ_UINT(3U, empty.columns);
    MANO_CHECK_EQ_UINT(0U, empty.rows);
    MANO_CHECK(fabsf(empty.height - 0.0F) < 0.001F);

    const mano_card_grid_layout_t plus = mano_cards_measure_grid(
        (mano_rect_t){0.0F, 0.0F, 568.0F, 0.0F}, 3U, true, &style);

    MANO_CHECK_EQ_UINT(3U, plus.columns);
    MANO_CHECK_EQ_UINT(2U, plus.rows);
    MANO_CHECK(fabsf(plus.height - (2.0F * 254.0F)) < 0.001F);

    // A zero stride cannot divide the row, so the grid falls back to a
    // single column of stacked cards.
    const mano_card_grid_style_t degenerate = {0.0F, 40.0F, 0.0F};

    const mano_card_grid_layout_t single = mano_cards_measure_grid(
        (mano_rect_t){0.0F, 0.0F, 500.0F, 0.0F}, 2U, false, &degenerate);

    MANO_CHECK_EQ_UINT(1U, single.columns);
    MANO_CHECK_EQ_UINT(2U, single.rows);
    MANO_CHECK(fabsf(single.height - 80.0F) < 0.001F);
}

static void check_fit_scrolled_grid(void) {
    const mano_card_grid_style_t style = MANO_DEFAULT_CARD_GRID_STYLE;

    // 720 - 32 = 688 fits four 162 dp cards with 12 dp gaps: 4 * 174 = 696,
    // and 8 cards take two rows of 254 dp, less than the 800 dp viewport.
    const mano_card_grid_fit_t roomy = mano_cards_fit_scrolled_grid(
        (mano_rect_t){0.0F, 0.0F, 720.0F, 800.0F}, 16.0F, 8U, false, &style);

    MANO_CHECK(fabsf(roomy.width - 688.0F) < 0.001F);
    MANO_CHECK_EQ_UINT(4U, roomy.layout.columns);
    MANO_CHECK_EQ_UINT(2U, roomy.layout.rows);
    MANO_CHECK(fabsf(roomy.layout.height - 508.0F) < 0.001F);

    // The same grid overflows a 400 dp viewport, so the second pass yields
    // the 10 dp scrollbar gutter: 688 - 10 = 678 fits only three columns,
    // and 8 cards then wrap onto three rows.
    const mano_card_grid_fit_t scrolled = mano_cards_fit_scrolled_grid(
        (mano_rect_t){0.0F, 0.0F, 720.0F, 400.0F}, 16.0F, 8U, false, &style);

    MANO_CHECK(fabsf(scrolled.width - 678.0F) < 0.001F);
    MANO_CHECK_EQ_UINT(3U, scrolled.layout.columns);
    MANO_CHECK_EQ_UINT(3U, scrolled.layout.rows);
    MANO_CHECK(fabsf(scrolled.layout.height - 762.0F) < 0.001F);

    // A plus card counts as one more cell when rows are rounded up.
    const mano_card_grid_fit_t plus = mano_cards_fit_scrolled_grid(
        (mano_rect_t){0.0F, 0.0F, 600.0F, 300.0F}, 16.0F, 2U, true, &style);

    MANO_CHECK(fabsf(plus.width - 568.0F) < 0.001F);
    MANO_CHECK_EQ_UINT(3U, plus.layout.columns);
    MANO_CHECK_EQ_UINT(1U, plus.layout.rows);

    // A region narrower than its own padding never yields a negative width.
    const mano_card_grid_fit_t narrow = mano_cards_fit_scrolled_grid(
        (mano_rect_t){0.0F, 0.0F, 20.0F, 10.0F}, 16.0F, 1U, false, &style);

    MANO_CHECK(fabsf(narrow.width - 0.0F) < 0.001F);
    MANO_CHECK_EQ_UINT(1U, narrow.layout.columns);
    MANO_CHECK_EQ_UINT(1U, narrow.layout.rows);
}

static void check_loading_box(void) {
    const mano_rect_t box = mano_cards_loading_box(
        (mano_rect_t){10.0F, 20.0F, 300.0F, 200.0F}, 24.0F);

    MANO_CHECK(fabsf(box.x - 34.0F) < 0.001F);
    MANO_CHECK(fabsf(box.y - 44.0F) < 0.001F);
    MANO_CHECK(fabsf(box.w - 252.0F) < 0.001F);
    MANO_CHECK(fabsf(box.h - 24.0F) < 0.001F);

    const mano_rect_t squeezed =
        mano_cards_loading_box((mano_rect_t){0.0F, 0.0F, 40.0F, 10.0F}, 24.0F);

    MANO_CHECK(fabsf(squeezed.w - 0.0F) < 0.001F);
}

static void check_card_view_defaults(void) {
    const mano_card_view_t view = mano_card_view_defaults();

    MANO_CHECK(view.name == NULL);
    MANO_CHECK_EQ_UINT(0U, view.name_size);
    MANO_CHECK(view.key == NULL);
    MANO_CHECK_EQ_UINT(0U, view.key_size);
    MANO_CHECK(view.image == MANO_TEXTURE_NONE);
    MANO_CHECK(view.fit == MANO_CARD_FIT_COVER);
    MANO_CHECK(view.name_tint.a == 0xFFU);
    MANO_CHECK(!view.selected);
    MANO_CHECK(!view.disabled);
    MANO_CHECK(!view.deletable);

    const mano_card_view_t init = MANO_CARD_VIEW_INIT;

    MANO_CHECK(init.image == MANO_TEXTURE_NONE);
    MANO_CHECK(init.fit == MANO_CARD_FIT_COVER);
    MANO_CHECK(init.name == NULL);
    MANO_CHECK(init.key == NULL);
    MANO_CHECK_EQ_UINT(0U, init.name_tint.a);
}

static void check_card_animation_math(void) {
    const mano_rect_t from = {10.0F, 20.0F, 162.0F, 242.0F};
    const mano_rect_t to = {184.0F, 20.0F, 162.0F, 242.0F};

    // A move starts on the old box and lands exactly on the new slot.
    const mano_rect_t start = mano_cards_glide_box(from, to, 0.0F);
    MANO_CHECK(fabsf(start.x - from.x) < 0.001F);
    MANO_CHECK(fabsf(start.y - from.y) < 0.001F);
    MANO_CHECK(fabsf(start.w - from.w) < 0.001F);
    MANO_CHECK(fabsf(start.h - from.h) < 0.001F);

    const mano_rect_t end = mano_cards_glide_box(from, to, 1.0F);
    MANO_CHECK(fabsf(end.x - to.x) < 0.001F);
    MANO_CHECK(fabsf(end.w - to.w) < 0.001F);

    // Halfway is the midpoint; a move may also change size on the way.
    const mano_rect_t middle = mano_cards_glide_box(from, to, 0.5F);
    MANO_CHECK(fabsf(middle.x - 97.0F) < 0.001F);
    MANO_CHECK(fabsf(middle.w - 162.0F) < 0.001F);

    // A quarter through, smoothstep is 0.15625 rather than the linear 0.25,
    // so the card eases in; three quarters through it is 0.84375, easing out.
    const mano_rect_t early = mano_cards_glide_box(from, to, 0.25F);
    MANO_CHECK(fabsf(early.x - (10.0F + (174.0F * 0.15625F))) < 0.001F);

    const mano_rect_t late = mano_cards_glide_box(from, to, 0.75F);
    MANO_CHECK(fabsf(late.x - (10.0F + (174.0F * 0.84375F))) < 0.001F);

    // Out-of-range progress clamps to the endpoints.
    MANO_CHECK(fabsf(mano_cards_glide_box(from, to, -1.0F).x - from.x) <
               0.001F);
    MANO_CHECK(fabsf(mano_cards_glide_box(from, to, 2.0F).x - to.x) < 0.001F);

    // Timed transitions ease with the same curve and finish on the duration.
    MANO_CHECK(fabsf(mano_cards_transition(0.0F, 0.2F) - 0.0F) < 0.001F);
    MANO_CHECK(fabsf(mano_cards_transition(0.05F, 0.2F) - 0.15625F) < 0.001F);
    MANO_CHECK(fabsf(mano_cards_transition(0.1F, 0.2F) - 0.5F) < 0.001F);
    MANO_CHECK(fabsf(mano_cards_transition(0.2F, 0.2F) - 1.0F) < 0.001F);
    MANO_CHECK(fabsf(mano_cards_transition(0.5F, 0.2F) - 1.0F) < 0.001F);
    MANO_CHECK(fabsf(mano_cards_transition(0.0F, 0.0F) - 1.0F) < 0.001F);
    MANO_CHECK(fabsf(mano_cards_transition(0.0F, -1.0F) - 1.0F) < 0.001F);

    // Scaling keeps the center, so an appearing or vanishing card stays put.
    const mano_rect_t shrunk = mano_cards_scale_box(from, 0.96F);
    MANO_CHECK(fabsf(shrunk.w - (162.0F * 0.96F)) < 0.001F);
    MANO_CHECK(fabsf(shrunk.h - (242.0F * 0.96F)) < 0.001F);
    MANO_CHECK(fabsf((shrunk.x + (shrunk.w * 0.5F)) -
                     (from.x + (from.w * 0.5F))) < 0.001F);
    MANO_CHECK(fabsf((shrunk.y + (shrunk.h * 0.5F)) -
                     (from.y + (from.h * 0.5F))) < 0.001F);

    const mano_rect_t same = mano_cards_scale_box(from, 1.0F);
    MANO_CHECK(fabsf(same.x - from.x) < 0.001F);
    MANO_CHECK(fabsf(same.y - from.y) < 0.001F);
    MANO_CHECK(fabsf(same.w - from.w) < 0.001F);
    MANO_CHECK(fabsf(same.h - from.h) < 0.001F);

    const mano_rect_t gone = mano_cards_scale_box(from, -1.0F);
    MANO_CHECK(fabsf(gone.w) < 0.001F);
    MANO_CHECK(fabsf(gone.h) < 0.001F);
}

static void check_card_identity(void) {
    // A card's stable key prefers the entry id, falls back to the name and
    // finally to a placeholder that cannot collide with real keys.
    char buffer[32];
    size_t size = 0U;
    const mano_card_view_t keyed = {
        .name = "Hero",
        .name_size = 4U,
        .key = "char-7",
        .key_size = 6U,
    };
    const char *identity =
        mano_cards_identity(&keyed, buffer, sizeof(buffer), 3U, &size);
    MANO_CHECK(identity == keyed.key);
    MANO_CHECK_EQ_UINT(6U, size);

    const mano_card_view_t named = {.name = "Hero", .name_size = 4U};
    identity = mano_cards_identity(&named, buffer, sizeof(buffer), 3U, &size);
    MANO_CHECK(identity == named.name);
    MANO_CHECK_EQ_UINT(4U, size);

    const mano_card_view_t blank = {0};
    identity = mano_cards_identity(&blank, buffer, sizeof(buffer), 12U, &size);
    MANO_CHECK(identity == buffer);
    MANO_CHECK_EQ_UINT(3U, size);
    MANO_CHECK(identity[0] == '\x02');

    // Identities only match when both are real and of the same length.
    MANO_CHECK(mano_cards_key_equal("char-7", 6U, "char-7", 6U));
    MANO_CHECK(!mano_cards_key_equal("char-7", 6U, "char-8", 6U));
    MANO_CHECK(!mano_cards_key_equal("char-7", 6U, "char-7", 4U));
    MANO_CHECK(!mano_cards_key_equal(NULL, 0U, NULL, 0U));
    MANO_CHECK(!mano_cards_key_equal("", 0U, "", 0U));
}

static void check_dropdown_state(void) {
    mano_dropdown_state_t state = {0};

    mano_dropdown_state_sync(&state, true, 2, 3U);
    MANO_CHECK(state.open);
    MANO_CHECK(state.has_selected);
    MANO_CHECK_EQ_UINT(2U, state.selected);
    MANO_CHECK_EQ_INT(2, mano_dropdown_state_index(&state));

    mano_dropdown_state_sync(&state, false, -1, 3U);
    MANO_CHECK(!state.open);
    MANO_CHECK(state.has_selected);
    MANO_CHECK_EQ_UINT(0U, state.selected);
    MANO_CHECK_EQ_INT(0, mano_dropdown_state_index(&state));

    mano_dropdown_state_sync(&state, true, 9, 3U);
    MANO_CHECK(state.open);
    MANO_CHECK_EQ_UINT(0U, state.selected);

    mano_dropdown_state_sync(&state, true, 1, 0U);
    MANO_CHECK(!state.open);
    MANO_CHECK(!state.has_selected);
    MANO_CHECK_EQ_UINT(0U, state.selected);
    MANO_CHECK_EQ_INT(-1, mano_dropdown_state_index(&state));
    MANO_CHECK_EQ_INT(-1, mano_dropdown_state_index(NULL));

    state.selected = 4U;
    state.has_selected = false;
    mano_dropdown_clamp_selected(&state, 3U);
    MANO_CHECK(state.has_selected);
    MANO_CHECK_EQ_UINT(0U, state.selected);

    state.selected = 1U;
    state.has_selected = true;
    mano_dropdown_clamp_selected(&state, 3U);
    MANO_CHECK(state.has_selected);
    MANO_CHECK_EQ_UINT(1U, state.selected);

    mano_dropdown_clamp_selected(&state, 0U);
    MANO_CHECK(!state.has_selected);
    MANO_CHECK_EQ_UINT(0U, state.selected);
}

static void check_form_rows(void) {
    const mano_rect_t area = {100.0F, 50.0F, 300.0F, 100.0F};

    const mano_row_boxes_t split =
        mano_form_split_row(area, 60.0F, (mano_row_share_t){0.34F});

    MANO_CHECK(fabsf(split.label.x - 100.0F) < 0.001F);
    MANO_CHECK(fabsf(split.label.y - 60.0F) < 0.001F);
    MANO_CHECK(fabsf(split.label.w - 102.0F) < 0.001F);
    MANO_CHECK(fabsf(split.label.h - MANO_ROW_HEIGHT) < 0.001F);
    MANO_CHECK(fabsf(split.control.x - 202.0F) < 0.001F);
    MANO_CHECK(fabsf(split.control.y - 60.0F) < 0.001F);
    MANO_CHECK(fabsf(split.control.w - 198.0F) < 0.001F);
    MANO_CHECK(fabsf(split.control.h - MANO_ROW_HEIGHT) < 0.001F);

    // A zero or negative share falls back to the default 34 % split.
    const mano_row_boxes_t fallback =
        mano_form_split_row(area, 60.0F, (mano_row_share_t){0.0F});

    MANO_CHECK(fabsf(fallback.label.w - 102.0F) < 0.001F);

    // The label and control halves tile the row with no gap or overlap.
    MANO_CHECK(fabsf((split.label.w + split.control.w) - area.w) < 0.001F);
}

static void check_contain_box(void) {
    const mano_rect_t wide =
        mano_form_contain_box((mano_rect_t){0.0F, 0.0F, 200.0F, 100.0F}, 1.0F);

    MANO_CHECK(fabsf(wide.x - 50.0F) < 0.001F);
    MANO_CHECK(fabsf(wide.y - 0.0F) < 0.001F);
    MANO_CHECK(fabsf(wide.w - 100.0F) < 0.001F);
    MANO_CHECK(fabsf(wide.h - 100.0F) < 0.001F);

    const mano_rect_t tall =
        mano_form_contain_box((mano_rect_t){0.0F, 0.0F, 100.0F, 200.0F}, 1.0F);

    MANO_CHECK(fabsf(tall.x - 0.0F) < 0.001F);
    MANO_CHECK(fabsf(tall.y - 50.0F) < 0.001F);
    MANO_CHECK(fabsf(tall.w - 100.0F) < 0.001F);
    MANO_CHECK(fabsf(tall.h - 100.0F) < 0.001F);

    const mano_rect_t box = {3.0F, 4.0F, 50.0F, 50.0F};
    const mano_rect_t unsized = mano_form_contain_box(box, 0.0F);

    MANO_CHECK(fabsf(unsized.x - box.x) < 0.001F);
    MANO_CHECK(fabsf(unsized.y - box.y) < 0.001F);
    MANO_CHECK(fabsf(unsized.w - box.w) < 0.001F);
    MANO_CHECK(fabsf(unsized.h - box.h) < 0.001F);
}

void mano_tests_game_ui(void) {
    check_measure_grid();
    check_fit_scrolled_grid();
    check_loading_box();
    check_card_view_defaults();
    check_card_animation_math();
    check_card_identity();
    check_dropdown_state();
    check_form_rows();
    check_contain_box();
}
