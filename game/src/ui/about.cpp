#include "mano/game/ui/about.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/about/document.h"
#include "mano/game/about/licenses_embedded.h"
#include "mano/game/core/state.h"
#include "mano/game/ui/screen.h"

namespace mano::game::ui {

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

/** The document pane takes the remaining width, so the list keeps a fixed
    share and long lines can never squeeze it to an unreadable width. */
constexpr float left_share = 0.3f;

constexpr float body_gap = 16.0f;
constexpr float column_gap = 16.0f;
constexpr float panel_padding = 16.0f;

/** The engine draws a scroll bar inside the box a scrolling region is given,
    so a column that must keep its content clear of the thumb reserves that
    width plus a small gap from inside its padding. */
constexpr float scrollbar_width = 10.0f;

constexpr float scroll_gap = 8.0f;
constexpr float row_height = 38.0f;
constexpr float list_row_gap = 4.0f;
constexpr float row_text_padding = 12.0f;
constexpr float version_height = 20.0f;
constexpr float version_gap = 12.0f;
constexpr float version_label_gap = 8.0f;
constexpr float document_title_height = 30.0f;
constexpr float document_title_gap = 10.0f;
constexpr float document_rule_gap = 10.0f;
constexpr float document_rule_width = 1.0f;
constexpr float document_spdx_gap = 16.0f;

/** Upper bound on the share of the title row the license identifier may take,
    so a long expression can never push the component name off the pane. */
constexpr float document_spdx_share = 0.55f;

constexpr float body_line_gap = 3.0f;

/** 1.45 times the body size, which keeps license prose readable without letting
    a single document grow to a screen and a half. */
constexpr float body_line_height = 27.5f;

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
    file: the texts are stored as their projects publish them instead of being
    shared by identifier, so every component carries the copyright lines of the
    version that ships. A `markdown` row is this project's own Markdown and is
    folded to prose only while it is drawn. Build-time tools (vcpkg, Gradle,
    Catch2, the shader compilers) never reach the player's binary, so they stay
    out of the list and live in THIRD-PARTY-NOTICES.md alone. */
constexpr license_row license_rows[] = {
    {i18n::key::aboutManotete, "AGPL-3.0-or-later", "LICENSE.txt"},
    {i18n::key::aboutSourceOffer, "", "SOURCE-OFFER.md", true},
    {i18n::key::aboutSdl, "Zlib AND BSD-3-Clause AND SunPro", "sdl.txt"},
    {i18n::key::aboutFreetype, "FTL OR GPL-2.0-or-later", "freetype.txt"},
    {i18n::key::aboutZlib, "Zlib", "zlib.txt"},
    {i18n::key::aboutWebp, "BSD-3-Clause", "libwebp.txt"},
    {i18n::key::aboutLame, "LGPL-2.0-only", "lame.txt"},
    {i18n::key::aboutMinimp3, "CC0-1.0", "minimp3.txt"},
    {i18n::key::aboutVorbis, "BSD-3-Clause", "libvorbis.txt"},
    {i18n::key::aboutOgg, "BSD-3-Clause", "libogg.txt"},
    {i18n::key::aboutEnet, "MIT", "enet.txt"},
    {i18n::key::aboutCurl, "curl AND ISC", "libcurl.txt"},
    {i18n::key::aboutMbedtls, "Apache-2.0 OR GPL-2.0-or-later", "mbedtls.txt"},
    {i18n::key::aboutOpenssl, "Apache-2.0", "openssl.txt"},
    {i18n::key::aboutJson, "MIT", "nlohmann-json.txt"},
    {i18n::key::aboutStb, "MIT OR Unlicense", "stb.txt"},
    {i18n::key::aboutOcticons, "MIT", "octicons.txt"},
    {i18n::key::aboutQwenTts, "Apache-2.0", "qwen3-tts.txt"},
    {i18n::key::aboutHunyuanMt, "Apache-2.0", "hy-mt2.txt"},
};

/** Returns an empty view when the document has no embedded text. */
std::string_view license_body(std::string_view file) {
    for (const about::embedded_license &entry : about::embedded_licenses) {
        if (entry.file == file) {
            return entry.text;
        }
    }

    return {};
}

text_style make_style(int size, const color &tint, text_align align,
                      float line_height) {
    text_style style;
    style.size = size;
    style.tint = tint;
    style.align = align;
    style.line_height = line_height;

    return style;
}

/** The width a column may use once its scroll bar is kept out of the way. */
float content_width(const rect &region) {
    return std::max(1.0f, region.w - scrollbar_width - scroll_gap);
}

void draw_panel(frame_state &frame, const rect &box) {
    const corners radius{theme::panel_radius};

    frame.draw->fill_rounded(box, theme::panel, radius);
    frame.draw->stroke(box, theme::border, radius, theme::stroke);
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

    const corners radius{theme::control_radius};

    frame.draw->fill_rounded(box, face, radius);
    frame.draw->stroke(box, line, radius, theme::stroke);

    text_style style =
        make_style(row_font, theme::body_text, text_align::Left, row_height);

    style.ellipsis = true;

    frame.text->draw(*frame.draw, label,
                     box.inset(row_text_padding, 0.0f, row_text_padding, 0.0f),
                     style);

    return pressed;
}

/** Selecting another document returns it to the top; the scroll offset lives
    in the widget state, so clearing it there is what actually moves the
    text. */
void reset_text_scroll(frame_state &frame, about_state &state) {
    engine::ui::widget_state &scroll = frame.state(widget_key("about-text"));

    scroll.scroll = 0.0f;
    scroll.scroll_shown = 0.0f;
    state.text_scroll = 0.0f;
}

void draw_version(frame_state &frame, const rect &box,
                  const std::string &version) {
    const text_style style =
        make_style(version_font, theme::secondary, text_align::Left, box.h);

    const std::string_view label = i18n::tr(i18n::key::aboutVersion);

    frame.text->draw(*frame.draw, label, box, style);

    const float shift = frame.text->measure(label, style) + version_label_gap;

    frame.text->draw(*frame.draw, version,
                     {box.x + shift, box.y, box.w - shift, box.h}, style);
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
        state.document_fade.target = 1.0f;
        state.document_fade.speed = 1.0f / about_document_fade_in_seconds;
    } else if (wanted != state.document) {
        if (state.document_fade.current <= 0.0f) {
            state.document = wanted;
            state.document_ready = false;
            state.document_phase = about_document_phase::In;
            state.document_fade.target = 1.0f;
            state.document_fade.speed = 1.0f / about_document_fade_in_seconds;
        } else {
            state.document_phase = about_document_phase::Out;
            state.document_fade.target = 0.0f;
            state.document_fade.speed = 1.0f / about_document_fade_out_seconds;
        }
    } else if (state.document_phase == about_document_phase::Out) {
        state.document_phase = about_document_phase::In;
        state.document_fade.target = 1.0f;
        state.document_fade.speed = 1.0f / about_document_fade_in_seconds;
    }

    if (state.document_phase == about_document_phase::In &&
        state.document_fade.settled()) {
        state.document_phase = about_document_phase::None;
    }
}

void build_document(about_state &state) {
    const license_row &row =
        license_rows[static_cast<std::size_t>(state.document)];

    const std::string_view body = license_body(row.file);

    state.document_text = row.markdown ? about::format_markdown(body)
                                       : about::format_license(body);

    state.document_ready = true;
}

/** Names the document and its license, so the prose below is attributable
    before it is read; both ends elide rather than overflow when the pane is
    narrow. A document that is not a license carries no identifier. */
void draw_document_header(frame_state &frame, const rect &box,
                          const license_row &row, float alpha) {
    const color text_tint = theme::body_text.scaled_alpha(alpha);
    const color spdx_tint = theme::secondary.scaled_alpha(alpha);

    text_style name_style =
        make_style(document_title_font, text_tint, text_align::Left, box.h);

    name_style.face = engine::ui::font_face::Title;
    name_style.ellipsis = true;

    text_style spdx_style =
        make_style(document_spdx_font, spdx_tint, text_align::Right, box.h);

    spdx_style.ellipsis = true;

    const float spdx_width =
        row.spdx.empty() ? 0.0f
                         : std::min(frame.text->measure(row.spdx, spdx_style),
                                    box.w * document_spdx_share);

    const float gap = spdx_width > 0.0f ? document_spdx_gap : 0.0f;

    const float name_width = std::max(box.w - spdx_width - gap, 0.0f);

    frame.text->draw(*frame.draw, i18n::tr(row.key),
                     {box.x, box.y, name_width, box.h}, name_style);

    if (spdx_width <= 0.0f) {
        return;
    }

    const rect spdx_box{box.x + name_width + gap, box.y, spdx_width, box.h};

    frame.text->draw(*frame.draw, row.spdx, spdx_box, spdx_style);
}

void draw_document_body(frame_state &frame, const rect &box, about_state &state,
                        float alpha) {
    const float width = content_width(box);

    const std::string_view text = state.document_text;

    text_style style =
        make_style(body_font, theme::body_text.scaled_alpha(alpha),
                   text_align::Left, body_line_height);

    style.wrap = true;
    style.line_gap = body_line_gap;

    const float height = frame.text->measure_height(text, style, width);

    state.text_scroll =
        engine::ui::scroll_area(frame, widget_key("about-text"), box, height);

    if (alpha > 0.0f) {
        const rect text_box{box.x, box.y - state.text_scroll, width, height};

        frame.text->draw(*frame.draw, text, text_box, style);
    }

    engine::ui::scroll_area_end(frame, widget_key("about-text"), box, height,
                                state.text_scroll, alpha);
}

} // namespace

void draw_about(core::state &game) {
    frame_state &frame = game.ui->frame();
    about_state &state = game.about;

    frame.draw->fill(frame.viewport, theme::backdrop);

    if (page_header(frame, i18n::tr(i18n::key::menuAbout))) {
        core::set_screen(game, core::screen::Menu);
    }

    const rect body = page_area(frame);
    const float top = body.y + header_height + body_gap;
    const float height = std::max(0.0f, body.bottom() - top);

    const float left_width = std::round(body.w * left_share);

    const rect left_panel{body.x, top, left_width, height};

    const rect right_panel{left_panel.right() + column_gap, top,
                           body.right() - left_panel.right() - column_gap,
                           height};

    draw_panel(frame, left_panel);
    draw_panel(frame, right_panel);

    const rect left_inner = left_panel.inset(panel_padding);
    const rect right_inner = right_panel.inset(panel_padding);

    const std::size_t count = std::size(license_rows);

    if (state.selected < 0 ||
        static_cast<std::size_t>(state.selected) >= count) {
        state.selected = 0;
    }

    const float list_width = content_width(left_inner);

    const rect version_box{left_inner.x, left_inner.bottom() - version_height,
                           list_width, version_height};

    const rect list_region{
        left_inner.x, left_inner.y, left_inner.w,
        std::max(0.0f, version_box.y - version_gap - left_inner.y)};

    const float pitch = row_height + list_row_gap;

    const float list_height = static_cast<float>(count) * pitch - list_row_gap;

    state.list_scroll = engine::ui::scroll_area(frame, widget_key("about-list"),
                                                list_region, list_height);

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{list_region.x,
                       list_region.y - state.list_scroll +
                           static_cast<float>(index) * pitch,
                       list_width, row_height};

        if (row.bottom() < list_region.y || row.y > list_region.bottom()) {
            continue;
        }

        if (draw_row(frame, widget_key("about-row", index), row,
                     i18n::tr(license_rows[index].key),
                     index == static_cast<std::size_t>(state.selected))) {
            state.selected = static_cast<int>(index);
        }
    }

    engine::ui::scroll_area_end(frame, widget_key("about-list"), list_region,
                                list_height, state.list_scroll);

    draw_version(frame, version_box, game.version);

    advance_fade(frame, state.document_fade);
    update_document(state);

    if (!state.document_ready) {
        build_document(state);
        reset_text_scroll(frame, state);
    }

    const float alpha = std::clamp(state.document_fade.current, 0.0f, 1.0f);

    const license_row &row =
        license_rows[static_cast<std::size_t>(state.document)];

    const float document_width = content_width(right_inner);

    const rect title_box{right_inner.x, right_inner.y, document_width,
                         document_title_height};

    draw_document_header(frame, title_box, row, alpha);

    const float rule_y = title_box.bottom() + document_rule_gap;

    const rect rule{right_inner.x, rule_y, document_width, document_rule_width};

    frame.draw->fill(rule, theme::border.scaled_alpha(alpha));

    const float body_top = rule_y + document_rule_width + document_title_gap;

    const rect document_region{right_inner.x, body_top, right_inner.w,
                               std::max(0.0f, right_inner.bottom() - body_top)};

    draw_document_body(frame, document_region, state, alpha);
}

} // namespace mano::game::ui
