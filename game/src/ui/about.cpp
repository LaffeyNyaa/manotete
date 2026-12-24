#include "manotete/game/ui/about.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/about/document.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

/// The document pane takes the remaining width, so the list keeps a fixed share
/// and long lines can never squeeze it to an unreadable width.
constexpr float left_share = 0.3F;

constexpr float body_gap = 16.0F;
constexpr float column_gap = 16.0F;
constexpr float panel_padding = 16.0F;

constexpr float row_height = 38.0F;
constexpr float list_row_gap = 4.0F;
constexpr float row_text_padding = 12.0F;
constexpr float version_height = 20.0F;
constexpr float version_gap = 12.0F;
constexpr float version_label_gap = 8.0F;
constexpr float document_title_height = 30.0F;
constexpr float document_title_gap = 10.0F;
constexpr float document_rule_gap = 10.0F;
constexpr float document_rule_width = 1.0F;
constexpr float document_spdx_gap = 16.0F;

/// Upper bound on the share of the title row the license identifier may take,
/// so a long expression can never push the component name off the pane.
constexpr float document_spdx_share = 0.55F;

constexpr float body_line_gap = 3.0F;

/// 1.45 times the body size, which keeps license prose readable without letting
/// a single document grow to a screen and a half.
constexpr float body_line_height = 27.5F;

constexpr int row_font = 18;
constexpr int body_font = 19;
constexpr int document_title_font = 22;
constexpr int document_spdx_font = 16;
constexpr int version_font = 16;

struct license_row {
    std::string_view key;
    std::string_view spdx;
    std::string_view file;
    bool markdown = false;
};

/// One row per document the page shows — the game itself, the source offer,
/// then every component that ships inside the build — each pointing at its own
/// upstream file rather than sharing texts by identifier. A `markdown` row is
/// this project's own prose, folded only while it is drawn. Build-time tools
/// never reach the player's binary, so they live in THIRD_PARTY_NOTICES.md
/// alone.
constexpr std::array<license_row, 19> license_rows = {
    {
        {
            .key = i18n::key::aboutManotete,
            .spdx = "AGPL-3.0-or-later",
            .file = "LICENSE.txt",
        },
        {
            .key = i18n::key::aboutSourceOffer,
            .spdx = "",
            .file = "SOURCE_OFFER.md",
            .markdown = true,
        },
        {
            .key = i18n::key::aboutSdl,
            .spdx = "Zlib AND BSD-3-Clause AND SunPro",
            .file = "sdl.txt",
        },
        {
            .key = i18n::key::aboutFreetype,
            .spdx = "FTL OR GPL-2.0-or-later",
            .file = "freetype.txt",
        },
        {.key = i18n::key::aboutZlib, .spdx = "Zlib", .file = "zlib.txt"},
        {
            .key = i18n::key::aboutWebp,
            .spdx = "BSD-3-Clause",
            .file = "libwebp.txt",
        },
        {
            .key = i18n::key::aboutVorbis,
            .spdx = "BSD-3-Clause",
            .file = "libvorbis.txt",
        },
        {
            .key = i18n::key::aboutOgg,
            .spdx = "BSD-3-Clause",
            .file = "libogg.txt",
        },
        {.key = i18n::key::aboutEnet, .spdx = "MIT", .file = "enet.txt"},
        {
            .key = i18n::key::aboutCurl,
            .spdx = "curl AND ISC",
            .file = "libcurl.txt",
        },
        {
            .key = i18n::key::aboutMbedtls,
            .spdx = "Apache-2.0 OR GPL-2.0-or-later",
            .file = "mbedtls.txt",
        },
        {
            .key = i18n::key::aboutOpenssl,
            .spdx = "Apache-2.0",
            .file = "openssl.txt",
        },
        {
            .key = i18n::key::aboutJson,
            .spdx = "MIT",
            .file = "nlohmann-json.txt",
        },
        {
            .key = i18n::key::aboutPicosha2,
            .spdx = "MIT",
            .file = "picosha2.txt",
        },
        {
            .key = i18n::key::aboutCppBase64,
            .spdx = "",
            .file = "cpp-base64.txt",
        },
        {
            .key = i18n::key::aboutStb,
            .spdx = "MIT OR Unlicense",
            .file = "stb.txt",
        },
        {
            .key = i18n::key::aboutOcticons,
            .spdx = "MIT",
            .file = "octicons.txt",
        },
        {
            .key = i18n::key::aboutHunyuanMt,
            .spdx = "Apache-2.0",
            .file = "hy-mt2.txt",
        },
    },
};

/// The rows this build actually carries: platform filtering leaves the license
/// text of a component that ships nowhere out of the binary, and its row
/// disappears with it. Positions index into `license_rows`.
struct license_row_order {
    std::array<std::size_t, std::size(license_rows)> index{};
    std::size_t count = 0;
};

license_row_order visible_license_rows() {
    license_row_order order;

    for (std::size_t row = 0; row < license_rows.size(); ++row) {
        if (about::embedded_license_present(license_rows.at(row).file)) {
            order.index.at(order.count) = row;
            ++order.count;
        }
    }

    return order;
}

/// The document height measured at `width`; the pane remeasures only when the
/// width it last cached is no longer the one it must draw at.
struct about_local {
    static float measured_document(frame &frame, about_state &state,
                                   std::string_view text,
                                   const text_style &style, float width);

    static bool draw_row(frame &frame, widget_id id, const rect &box,
                         std::string_view label, bool selected);

    static void reset_text_scroll(frame &frame, about_state &state);

    static void draw_version(frame &frame, const rect &box,
                             std::string_view version);

    static void update_document(about_state &state,
                                const license_row_order &order);

    static void build_document(about_state &state,
                               const license_row_order &order);

    static void draw_document_header(frame &frame, const rect &box,
                                     const license_row &row, float alpha);

    static void draw_document_body(frame &frame, const rect &box,
                                   about_state &state, float alpha);
};

float about_local::measured_document(frame &frame, about_state &state,
                                     std::string_view text,
                                     const text_style &style, float width) {
    if (state.document_text_width != width) {
        state.document_text_width = width;

        state.document_text_height =
            frame.surfaces().text().measure_height(text, style, width);
    }

    return state.document_text_height;
}

/// The selected row glides into a tinted face and a stronger stroke so the
/// current document is obvious at a glance without ever switching hard.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param id Widget identifier carrying pressed state across frames.
/// @param box Rectangle the widget occupies in logical pixels.
/// @param label Display label drawn for the control.
/// @param selected True when the row or option currently has selection.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
bool about_local::draw_row(frame &frame, widget_id id, const rect &box,
                           std::string_view label, bool selected) {
    const row_paint paint =
        list_row_helpers::list_row(frame, id, box, {.selected = selected});

    const float blend = paint.blend;

    text_style style = engine::ui::make_text_style(
        row_font,
        engine::ui::mix(theme::body_text, theme::body_text_hover, blend),
        text_align::Left, row_height);

    style.ellipsis = true;

    frame.surfaces().text().draw(
        frame.surfaces().draw(), label,
        box.inset(row_text_padding, 0.0F, row_text_padding, 0.0F), style);

    return paint.pressed;
}

/// Selecting another document returns it to the top; the scroll offset lives
/// in the widget state, so clearing it there is what actually moves the
/// text.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Mutable state updated during the call.
void about_local::reset_text_scroll(frame &frame, about_state &state) {
    frame.scrolling().scroll_reset(widget_key("about-text"));
    state.text_scroll = 0.0F;
}

void about_local::draw_version(frame &frame, const rect &box,
                               std::string_view version) {
    const text_style style = engine::ui::make_text_style(
        version_font, theme::secondary, text_align::Left, box.h);

    const std::string_view label = i18n::tr(i18n::key::aboutVersion);

    frame.surfaces().text().draw(frame.surfaces().draw(), label, box, style);

    const float shift =
        frame.surfaces().text().measure(label, style) + version_label_gap;

    frame.surfaces().text().draw(
        frame.surfaces().draw(), version,
        {.x = box.x + shift, .y = box.y, .w = box.w - shift, .h = box.h},
        style);
}

/// Routes the transition between documents: the pane fades out first, the
/// document is swapped only while it is invisible, and the new one fades back
/// in. A row picked during the fade only moves the target, so the pane always
/// ends on the latest choice instead of restarting for each click. Selection is
/// in visible-row order, so the bound tracks the rows this build carries.
/// @param state Mutable state updated during the call.
/// @param order Read-only license_row_order borrowed for the call.
void about_local::update_document(about_state &state,
                                  const license_row_order &order) {
    const std::size_t wanted = std::min(state.selected, order.count - 1);

    if (state.document_phase == about_document_phase::Out &&
        state.document_fade.settled()) {
        state.document = wanted;
        state.document_ready = false;
        state.document_phase = about_document_phase::In;
        state.document_fade.sync(true);
        state.document_fade.speed = 1.0F / about_document_fade_in_seconds;
    } else if (wanted != state.document) {
        if (!state.document_fade.visible()) {
            state.document = wanted;
            state.document_ready = false;
            state.document_phase = about_document_phase::In;
            state.document_fade.sync(true);
            state.document_fade.speed = 1.0F / about_document_fade_in_seconds;
        } else {
            state.document_phase = about_document_phase::Out;
            state.document_fade.sync(false);
            state.document_fade.speed = 1.0F / about_document_fade_out_seconds;
        }
    } else if (state.document_phase == about_document_phase::Out) {
        state.document_phase = about_document_phase::In;
        state.document_fade.sync(true);
        state.document_fade.speed = 1.0F / about_document_fade_in_seconds;
    }

    if (state.document_phase == about_document_phase::In &&
        state.document_fade.settled()) {
        state.document_phase = about_document_phase::None;
    }
}

void about_local::build_document(about_state &state,
                                 const license_row_order &order) {
    const license_row &row = license_rows.at(order.index.at(state.document));

    const std::string_view body = about::embedded_license_text(row.file);

    state.document_text = row.markdown ? about::format_markdown(body)
                                       : about::format_license(body);

    state.document_ready = true;
    state.document_text_width = 0.0F;
}

/// Names the document and its license, so the prose below is attributable
/// before it is read; both ends elide rather than overflow when the pane is
/// narrow. A document that is not a license carries no identifier.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param box Rectangle the widget occupies in logical pixels.
/// @param row Row rectangle in logical pixels.
/// @param alpha Clamped alpha in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void about_local::draw_document_header(frame &frame, const rect &box,
                                       const license_row &row, float alpha) {
    const color text_tint = theme::body_text.scaled_alpha(alpha);
    const color spdx_tint = theme::secondary.scaled_alpha(alpha);

    text_style name_style = engine::ui::make_text_style(
        document_title_font, text_tint, text_align::Left, box.h);

    name_style.face = engine::ui::font_face::Title;
    name_style.ellipsis = true;

    text_style spdx_style = engine::ui::make_text_style(
        document_spdx_font, spdx_tint, text_align::Right, box.h);

    spdx_style.ellipsis = true;

    const float spdx_width =
        row.spdx.empty()
            ? 0.0F
            : std::min(frame.surfaces().text().measure(row.spdx, spdx_style),
                       box.w * document_spdx_share);

    const float gap = spdx_width > 0.0F ? document_spdx_gap : 0.0F;

    const float name_width = std::max(box.w - spdx_width - gap, 0.0F);

    frame.surfaces().text().draw(
        frame.surfaces().draw(), i18n::tr(row.key),
        {.x = box.x, .y = box.y, .w = name_width, .h = box.h}, name_style);

    if (spdx_width <= 0.0F) {
        return;
    }

    const rect spdx_box{
        .x = box.x + name_width + gap,
        .y = box.y,
        .w = spdx_width,
        .h = box.h,
    };

    frame.surfaces().text().draw(frame.surfaces().draw(), row.spdx, spdx_box,
                                 spdx_style);
}

void about_local::draw_document_body(frame &frame, const rect &box,
                                     about_state &state, float alpha) {
    const std::string_view text = state.document_text;

    text_style style = engine::ui::make_text_style(
        body_font, theme::body_text.scaled_alpha(alpha), text_align::Left,
        body_line_height);

    style.wrap = true;
    style.line_gap = body_line_gap;

    // A column only pays for its bar once the text actually scrolls it, so a
    // short document wraps at the full width and the width stays stable:
    // narrowing can only grow the text, never shrink it back out of scrolling.
    float width = std::max(1.0F, box.w);

    float height =
        about_local::measured_document(frame, state, text, style, width);

    if (engine::ui::widget_detail::scrolls(box, height)) {
        const float scrolled_width =
            std::max(1.0F, box.w - engine::ui::widget_detail::scroll_gutter);

        height = about_local::measured_document(frame, state, text, style,
                                                scrolled_width);

        width = scrolled_width;
    }

    state.text_scroll =
        frame.scrolling().scroll_area(widget_key("about-text"), box, height);

    if (alpha > 0.0F) {
        const rect text_box{
            .x = box.x,
            .y = box.y - state.text_scroll,
            .w = width,
            .h = height,
        };

        frame.surfaces().text().draw(frame.surfaces().draw(), text, text_box,
                                     style);
    }

    frame.scrolling().scroll_area_end(
        widget_key("about-text"), box,
        {.content_height = height, .offset = state.text_scroll}, alpha);
}
} // namespace

void ui::screen_host::draw_about_license_list(core::game &game, frame &frame,
                                              const rect &left_panel,
                                              const rect &left_inner) {
    about_state &state = game.about();
    const license_row_order order = visible_license_rows();
    const std::size_t count = order.count;

    if (std::cmp_greater_equal(state.selected, count)) {
        state.selected = 0;
    }

    const float pitch = row_height + list_row_gap;

    const rect list_region{
        .x = left_inner.x,
        .y = left_inner.y,
        .w = left_inner.w,
        .h = std::max(0.0F, left_inner.bottom() - version_height - version_gap -
                                left_inner.y),
    };

    const float list_height =
        (static_cast<float>(count) * pitch) - list_row_gap;

    state.list_scroll = frame.scrolling().scroll_area(widget_key("about-list"),
                                                      list_region, list_height);

    const float list_width = engine::ui::widget_detail::scroll_content_width(
        list_region, list_height);

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{
            .x = list_region.x,
            .y = list_region.y - state.list_scroll +
                 (static_cast<float>(index) * pitch),
            .w = list_width,
            .h = row_height,
        };

        if (row.bottom() < list_region.y || row.y > list_region.bottom()) {
            continue;
        }

        if (about_local::draw_row(
                frame, widget_key("about-row", index), row,
                i18n::tr(license_rows.at(order.index.at(index)).key),
                index == state.selected)) {
            state.selected = index;
        }
    }

    frame.scrolling().scroll_area_end(
        widget_key("about-list"), list_region,
        {.content_height = list_height, .offset = state.list_scroll}, 1.0F);

    about_local::draw_version(frame,
                              {
                                  .x = left_inner.x,
                                  .y = left_panel.bottom() - version_height,
                                  .w = list_width,
                                  .h = version_height,
                              },
                              game.version());
}

void ui::screen_host::draw_about_document(core::game &game, frame &frame,
                                          const rect &right_inner) {
    about_state &state = game.about();
    const license_row_order order = visible_license_rows();

    screen_helpers::advance_fade(frame, state.document_fade);
    about_local::update_document(state, order);

    if (!state.document_ready) {
        about_local::build_document(state, order);
        about_local::reset_text_scroll(frame, state);
    }

    const float alpha = state.document_fade.alpha();
    const license_row &row = license_rows.at(order.index.at(state.document));
    const float document_width = right_inner.w;

    const rect title_box{
        .x = right_inner.x,
        .y = right_inner.y,
        .w = document_width,
        .h = document_title_height,
    };

    about_local::draw_document_header(frame, title_box, row, alpha);

    const float rule_y = title_box.bottom() + document_rule_gap;

    frame.surfaces().draw().fill(
        {
            .x = right_inner.x,
            .y = rule_y,
            .w = document_width,
            .h = document_rule_width,
        },
        theme::border.scaled_alpha(alpha));

    const float body_top = rule_y + document_rule_width + document_title_gap;

    const rect document_region{
        .x = right_inner.x,
        .y = body_top,
        .w = right_inner.w,
        .h = std::max(0.0F, right_inner.bottom() - body_top),
    };

    about_local::draw_document_body(frame, document_region, state, alpha);
}

void ui::screen_host::draw_about() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    if (screen_helpers::page_header(frame, i18n::tr(i18n::key::menuAbout))) {
        game.screens().set_screen(core::screen::Menu);
    }

    const rect body = page_body(frame, body_gap);
    const float top = body.y;
    const float height = std::max(0.0F, body.h);
    const float left_width = std::round(body.w * left_share);

    const rect left_panel{.x = body.x, .y = top, .w = left_width, .h = height};

    const rect right_panel{
        .x = left_panel.right() + column_gap,
        .y = top,
        .w = body.right() - left_panel.right() - column_gap,
        .h = height,
    };

    screen_helpers::page_panel(frame, left_panel);
    screen_helpers::page_panel(frame, right_panel);

    draw_about_license_list(game, frame, left_panel,
                            left_panel.inset(panel_padding));

    draw_about_document(game, frame, right_panel.inset(panel_padding));
}
} // namespace manotete::game::ui
