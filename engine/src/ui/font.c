#include "manotete/engine/ui/font.h"

#include "manotete/engine/ui/font_discovery.h"

mano_text_result_t mano_find_body_path(void) {
    return mano_font_discovery_body();
}

mano_text_result_t mano_find_title_path(void) {
    return mano_font_discovery_title();
}

mano_text_result_t mano_find_fallback_path(void) {
    return mano_font_discovery_fallback();
}
