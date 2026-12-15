#include "manotete/game/ui/about.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/about/document.h"
#include "manotete/game/about/licenses_embedded.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

/** The document pane takes the remaining width, so the list keeps a fixed share
    and long lines can never squeeze it to an unreadable width. */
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

/** Upper bound on the share of the title row the license identifier may take,
    so a long expression can never push the component name off the pane. */
constexpr float document_spdx_share = 0.55F;

constexpr float body_line_gap = 3.0F;

/** 1.45 times the body size, which keeps license prose readable without letting
    a single document grow to a screen and a half. */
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

/** One row per document the page shows — the game itself, the source offer,
    then every component that ships inside the build — each pointing at its own
    upstream file rather than sharing texts by identifier. A `markdown` row is
    this project's own prose, folded only while it is drawn. Build-time tools
    never reach the player's binary, so they live in THIRD_PARTY_NOTICES.md
    alone. */
constexpr std::array<license_row, 18> license_rows = {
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
            .key = i18n::key::aboutLame,
            .spdx = "LGPL-2.0-only",
            .file = "lame.txt",
        },
        {
            .key = i18n::key::aboutMinimp3,
            .spdx = "CC0-1.0",
            .file = "minimp3.txt",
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

std::string_view license_body(std::string_view file) {
    const std::span<const about::embedded_license> licenses{
        static_cast<const about::embedded_license *>(about::embedded_licenses),
        about::embedded_license_count};

    const auto entry = std::ranges::find_if(
        licenses, [file](const about::embedded_license &item) {
            return item.file == file;
        });

    if (entry == licenses.end()) {
        return {};
    }

    return entry->text;
}

/** The document height measured at `width`; the pane remeasures only when the
    width it last cached is no longer the one it must draw at. */
float measured_document(frame_state &frame, about_state &state,
                        std::string_view text, const text_style &style,
                        float width) {
    if (state.document_text_width != width) {
        state.document_text_width = width;

        state.document_text_height =
            frame.text->measure_height(text, style, width);
    }

    return state.document_text_height;
}

/** The selected row keeps an accent face so the current document is obvious at
    a glance even while the list scrolls. */
bool draw_row(frame_state &frame, widget_id id, const rect &box,
              std::string_view label, bool selected) {
    engine::ui::widget_state &widget = frame.state(id);
    const bool pressed = engine::ui::pressable(frame, id, box, widget, true);

    color face = selected ? theme::accent_soft
                          : engine::ui::mix(theme::control,
                                            theme::control_hover, widget.hover);

    face = engine::ui::mix(face, theme::control_press, widget.press);

    const color line =
        selected
            ? theme::accent
            : engine::ui::mix(theme::border, theme::border_hover, widget.hover);

    const corners radius = engine::ui::uniform_corners(theme::control_radius);

    frame.draw->fill_rounded(box, face, radius);
    frame.draw->stroke(box, line, radius, theme::stroke);

    text_style style = engine::ui::make_text_style(
        row_font, theme::body_text, text_align::Left, row_height);

    style.ellipsis = true;

    frame.text->draw(*frame.draw, label,
                     box.inset(row_text_padding, 0.0F, row_text_padding, 0.0F),
                     style);

    return pressed;
}

/** Selecting another document returns it to the top; the scroll offset lives
    in the widget state, so clearing it there is what actually moves the
    text. */
void reset_text_scroll(frame_state &frame, about_state &state) {
    engine::ui::scroll_reset(frame, widget_key("about-text"));
    state.text_scroll = 0.0F;
}

void draw_version(frame_state &frame, const rect &box,
                  std::string_view version) {
    const text_style style = engine::ui::make_text_style(
        version_font, theme::secondary, text_align::Left, box.h);

    const std::string_view label = i18n::tr(i18n::key::aboutVersion);

    frame.text->draw(*frame.draw, label, box, style);

    const float shift = frame.text->measure(label, style) + version_label_gap;

    frame.text->draw(
        *frame.draw, version,
        {.x = box.x + shift, .y = box.y, .w = box.w - shift, .h = box.h},
        style);
}

/** Routes the transition between documents: the pane fades out first, the
    document is swapped only while it is invisible, and the new one fades back
    in. A row picked during the fade only moves the target, so the pane always
    ends on the latest choice instead of restarting for each click. */
void update_document(about_state &state) {
    const int wanted = std::clamp(
        state.selected, 0, static_cast<int>(std::size(license_rows)) - 1);

    if (state.document_phase == about_document_phase::Out &&
        state.document_fade.settled()) {
        state.document = wanted;
        state.document_ready = false;
        state.document_phase = about_document_phase::In;
        state.document_fade.target = 1.0F;
        state.document_fade.speed = 1.0F / about_document_fade_in_seconds;
    } else if (wanted != state.document) {
        if (state.document_fade.current <= 0.0F) {
            state.document = wanted;
            state.document_ready = false;
            state.document_phase = about_document_phase::In;
            state.document_fade.target = 1.0F;
            state.document_fade.speed = 1.0F / about_document_fade_in_seconds;
        } else {
            state.document_phase = about_document_phase::Out;
            state.document_fade.target = 0.0F;
            state.document_fade.speed = 1.0F / about_document_fade_out_seconds;
        }
    } else if (state.document_phase == about_document_phase::Out) {
        state.document_phase = about_document_phase::In;
        state.document_fade.target = 1.0F;
        state.document_fade.speed = 1.0F / about_document_fade_in_seconds;
    }

    if (state.document_phase == about_document_phase::In &&
        state.document_fade.settled()) {
        state.document_phase = about_document_phase::None;
    }
}

void build_document(about_state &state) {
    const license_row &row =
        license_rows.at(static_cast<std::size_t>(state.document));

    const std::string_view body = license_body(row.file);

    state.document_text = row.markdown ? about::format_markdown(body)
                                       : about::format_license(body);

    state.document_ready = true;
    state.document_text_width = 0.0F;
}

/** Names the document and its license, so the prose below is attributable
    before it is read; both ends elide rather than overflow when the pane is
    narrow. A document that is not a license carries no identifier. */
void draw_document_header(frame_state &frame, const rect &box,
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
        row.spdx.empty() ? 0.0F
                         : std::min(frame.text->measure(row.spdx, spdx_style),
                                    box.w * document_spdx_share);

    const float gap = spdx_width > 0.0F ? document_spdx_gap : 0.0F;

    const float name_width = std::max(box.w - spdx_width - gap, 0.0F);

    frame.text->draw(*frame.draw, i18n::tr(row.key),
                     {.x = box.x, .y = box.y, .w = name_width, .h = box.h},
                     name_style);

    if (spdx_width <= 0.0F) {
        return;
    }

    const rect spdx_box{
        .x = box.x + name_width + gap,
        .y = box.y,
        .w = spdx_width,
        .h = box.h,
    };

    frame.text->draw(*frame.draw, row.spdx, spdx_box, spdx_style);
}

void draw_document_body(frame_state &frame, const rect &box, about_state &state,
                        float alpha) {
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

    float height = measured_document(frame, state, text, style, width);

    if (engine::ui::widget_detail::scrolls(box, height)) {
        const float scrolled_width =
            std::max(1.0F, box.w - engine::ui::widget_detail::scroll_gutter);

        height = measured_document(frame, state, text, style, scrolled_width);
        width = scrolled_width;
    }

    state.text_scroll =
        engine::ui::scroll_area(frame, widget_key("about-text"), box, height);

    if (alpha > 0.0F) {
        const rect text_box{
            .x = box.x,
            .y = box.y - state.text_scroll,
            .w = width,
            .h = height,
        };

        frame.text->draw(*frame.draw, text, text_box, style);
    }

    engine::ui::scroll_area_end(
        frame, widget_key("about-text"), box,
        {.content_height = height, .offset = state.text_scroll}, alpha);
}
} // namespace

void draw_about(core::state &game) {
    frame_state &frame = game.ui->frame();
    about_state &state = game.about;

    frame.draw->fill(frame.viewport, theme::backdrop);

    if (page_header(frame, i18n::tr(i18n::key::menuAbout))) {
        core::set_screen(game, core::screen::Menu);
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

    page_panel(frame, left_panel);
    page_panel(frame, right_panel);

    const rect left_inner = left_panel.inset(panel_padding);
    const rect right_inner = right_panel.inset(panel_padding);

    const std::size_t count = std::size(license_rows);

    if (state.selected < 0 || std::cmp_greater_equal(state.selected, count)) {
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

    state.list_scroll = engine::ui::scroll_area(frame, widget_key("about-list"),
                                                list_region, list_height);

    const float list_width = engine::ui::widget_detail::scroll_content_width(
        list_region, list_height);

    const rect version_box{
        .x = left_inner.x,
        .y = left_inner.bottom() - version_height,
        .w = list_width,
        .h = version_height,
    };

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

        if (draw_row(frame, widget_key("about-row", index), row,
                     i18n::tr(license_rows.at(index).key),
                     std::cmp_equal(index, state.selected))) {
            state.selected = static_cast<int>(index);
        }
    }

    engine::ui::scroll_area_end(
        frame, widget_key("about-list"), list_region,
        {.content_height = list_height, .offset = state.list_scroll}, 1.0F);

    draw_version(frame, version_box, game.version);

    advance_fade(frame, state.document_fade);
    update_document(state);

    if (!state.document_ready) {
        build_document(state);
        reset_text_scroll(frame, state);
    }

    const float alpha = std::clamp(state.document_fade.current, 0.0F, 1.0F);

    const license_row &row =
        license_rows.at(static_cast<std::size_t>(state.document));

    const float document_width = right_inner.w;

    const rect title_box{
        .x = right_inner.x,
        .y = right_inner.y,
        .w = document_width,
        .h = document_title_height,
    };

    draw_document_header(frame, title_box, row, alpha);

    const float rule_y = title_box.bottom() + document_rule_gap;

    const rect rule{
        .x = right_inner.x,
        .y = rule_y,
        .w = document_width,
        .h = document_rule_width,
    };

    frame.draw->fill(rule, theme::border.scaled_alpha(alpha));

    const float body_top = rule_y + document_rule_width + document_title_gap;

    const rect document_region{
        .x = right_inner.x,
        .y = body_top,
        .w = right_inner.w,
        .h = std::max(0.0F, right_inner.bottom() - body_top),
    };

    draw_document_body(frame, document_region, state, alpha);
}
} // namespace manotete::game::ui
