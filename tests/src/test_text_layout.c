#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/glyph_cache.h"
#include "manotete/engine/ui/text_engine_state.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_layout_builder.h"
#include "manotete/engine/ui/text_rasterizer.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/about/document.h"
#include "manotete/game/about/embedded_documents.h"
#include "manotete/tests/test_harness.h"

static bool layout_space_weight(void) {
    mano_text_engine_state_t state = {0};

    mano_font_set_init(&state.fonts);

    if (mano_load_font_set(&state.fonts) != MANO_OK ||
        mano_text_rasterizer_create(&state.fonts, &state.rasterizer) !=
            MANO_OK) {
        mano_font_set_release(&state.fonts);
        return true;
    }

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    mano_text_layout_t spaced;
    mano_text_layout_t joined;

    mano_text_layout_init(&spaced);
    mano_text_layout_init(&joined);

    const bool built =
        mano_text_layout_build(&state, "a b", 3U, &style, 0.0F, false, false,
                               &spaced) == MANO_OK &&
        mano_text_layout_build(&state, "ab", 2U, &style, 0.0F, false, false,
                               &joined) == MANO_OK;

    const bool wider = built && spaced.width > joined.width;

    MANO_CHECK(built);
    MANO_CHECK(wider);

    mano_text_layout_release(&spaced);
    mano_text_layout_release(&joined);
    mano_text_rasterizer_destroy(state.rasterizer);
    mano_font_set_release(&state.fonts);
    return wider;
}

static void glyph_cache_keeps_invisible_advance(void) {
    mano_text_engine_state_t state = {0};

    const mano_baked_glyph_t space = {
        .face = MANO_FONT_FACE_BODY,
        .codepoint = ' ',
        .visible = false,
        .advance = 0.35F,
    };

    MANO_REQUIRE(mano_glyph_cache_store_baked(&state, &space, false) != NULL);

    const mano_text_glyph_t *first =
        mano_glyph_cache_store_baked(&state, &space, false);

    MANO_CHECK(first != NULL);

    if (first != NULL) {
        MANO_CHECK(first->visible == false);
        MANO_CHECK(first->advance == space.advance);
    }

    const mano_text_glyph_t *second =
        mano_glyph_cache_store_baked(&state, &space, false);

    MANO_CHECK(second != NULL);

    if (second != NULL) {
        MANO_CHECK(second->advance == space.advance);
    }

    free(state.glyphs);
}

static void check_license_spaces(void) {
    size_t size = 0U;

    const char *license =
        mano_about_embedded_documents_license_text("LICENSE.txt", 11U, &size);

    MANO_REQUIRE(license != NULL);

    const mano_text_result_t formatted =
        mano_about_format_license(license, size);

    MANO_REQUIRE(formatted.status == MANO_OK);

    MANO_CHECK(strstr(formatted.text, "GNU AFFERO GENERAL PUBLIC LICENSE") !=
               NULL);

    free(formatted.text);
}

void mano_tests_text_layout(void) {
    glyph_cache_keeps_invisible_advance();

    if (!layout_space_weight()) {
        return;
    }

    check_license_spaces();
}
