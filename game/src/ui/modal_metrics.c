#include "manotete/game/ui/modal_metrics.h"

mano_modal_list_layout_t
mano_modal_list_layout(mano_modal_layout_input_t input) {
    const float available = input.viewport_height - (input.margin * 2.0F) -
                            input.dialog_overhead - input.fixed_body;

    const float clamped = available > 0.0F ? available : 0.0F;

    const float list_height =
        input.clamp_to_viewport
            ? (input.rows_height < clamped ? input.rows_height : clamped)
            : input.rows_height;

    const float list_top = input.content_y + input.header_height;

    mano_modal_list_layout_t result;
    result.height = input.dialog_overhead + input.fixed_body + list_height;
    result.list_height = list_height;
    result.list_y = list_top;
    result.footer_top = list_top + list_height + input.footer_gap;
    return result;
}
