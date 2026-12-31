#include "manotete/game/about/document_format.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/game/text/builder.h"

// Symbols the interface font cannot draw, folded to ASCII while rendering so
// the stored license text stays byte for byte upstream's. Sorted by code point
// for the binary search.
typedef struct glyph_fold {
    uint32_t from;
    const char *to;
} glyph_fold;

static const glyph_fold GLYPH_FOLDS[] = {
    {0x00A0U, " "},   {0x00A7U, "Sec. "}, {0x00A9U, "(c)"}, {0x00ABU, "\""},
    {0x00AEU, "(r)"}, {0x00B0U, "deg"},   {0x00B7U, "*"},   {0x00BBU, "\""},
    {0x00D7U, "x"},   {0x2002U, " "},     {0x2003U, " "},   {0x2007U, " "},
    {0x2008U, " "},   {0x2009U, " "},     {0x200AU, " "},   {0x200BU, ""},
    {0x200CU, ""},    {0x200DU, ""},      {0x2010U, "-"},   {0x2011U, "-"},
    {0x2012U, "-"},   {0x2013U, "-"},     {0x2014U, " - "}, {0x2015U, "-"},
    {0x2018U, "'"},   {0x2019U, "'"},     {0x201AU, ","},   {0x201BU, "'"},
    {0x201CU, "\""},  {0x201DU, "\""},    {0x201EU, "\""},  {0x2026U, "..."},
    {0x202FU, " "},   {0x205FU, " "},     {0x2060U, ""},    {0x2122U, "(tm)"},
    {0x2212U, "-"},   {0xFEFFU, ""},
};

static const size_t GLYPH_FOLD_COUNT =
    sizeof(GLYPH_FOLDS) / sizeof(GLYPH_FOLDS[0]);

static const char *const PARAGRAPH_BREAK = "\n\n";

static const char *const BULLET_PREFIX = "- ";

static const glyph_fold *find_fold(uint32_t code) {
    size_t low = 0U;
    size_t high = GLYPH_FOLD_COUNT;

    while (low < high) {
        const size_t middle = low + ((high - low) / 2U);

        if (GLYPH_FOLDS[middle].from < code) {
            low = middle + 1U;
        } else {
            high = middle;
        }
    }

    if (low < GLYPH_FOLD_COUNT && GLYPH_FOLDS[low].from == code) {
        return &GLYPH_FOLDS[low];
    }

    return NULL;
}

static mano_status_t append_folded(mano_text_builder_t *out, const char *text,
                                   size_t size) {
    size_t offset = 0U;

    while (offset < size) {
        const mano_utf8_codepoint_t decoded =
            mano_utf8_decode(text, size, offset);

        if (decoded.length == 0U) {
            break;
        }

        mano_status_t status = MANO_OK;

        if (decoded.code == '\n') {
            status = mano_text_builder_push(out, '\n');
        } else if (decoded.code < 0x20U || decoded.code == 0x7FU ||
                   (decoded.code >= 0x80U && decoded.code <= 0x9FU)) {
            // Tabs and other control codes have no glyph in the interface
            // font, so they become spaces instead of drawing placeholders.
            status = mano_text_builder_push(out, ' ');
        } else if (decoded.code < 0x80U) {
            status = mano_text_builder_push(out, (char)decoded.code);
        } else {
            const glyph_fold *found = find_fold(decoded.code);

            // A symbol with no fold has no glyph in the interface font, so it
            // is dropped rather than left to draw as a placeholder box.
            if (found != NULL) {
                status = mano_text_builder_append_cstr(out, found->to);
            }
        }

        if (status != MANO_OK) {
            return status;
        }

        offset += decoded.length;
    }

    return MANO_OK;
}

static bool is_separator_line(const char *line, size_t size) {
    if (size < 3U) {
        return false;
    }

    const char glyph = line[0];

    const bool prose = (glyph >= 'A' && glyph <= 'Z') ||
                       (glyph >= 'a' && glyph <= 'z') ||
                       (glyph >= '0' && glyph <= '9') || glyph == ' ';

    if (prose) {
        return false;
    }

    for (size_t index = 1U; index < size; ++index) {
        if (line[index] != glyph) {
            return false;
        }
    }

    return true;
}

// Trims trailing `\r`, spaces and tabs, then leading spaces and tabs.
static void trim_line(const char **line, size_t *size) {
    while (*size > 0U &&
           ((*line)[*size - 1U] == '\r' || (*line)[*size - 1U] == ' ' ||
            (*line)[*size - 1U] == '\t')) {
        *size -= 1U;
    }

    while (*size > 0U && ((*line)[0] == ' ' || (*line)[0] == '\t')) {
        *line += 1;
        *size -= 1U;
    }
}

static bool is_web_target(const char *target, size_t size) {
    static const char HTTPS[] = "https://";
    static const char HTTP[] = "http://";

    if (size >= sizeof(HTTPS) - 1U &&
        memcmp(target, HTTPS, sizeof(HTTPS) - 1U) == 0) {
        return true;
    }

    return size >= sizeof(HTTP) - 1U &&
           memcmp(target, HTTP, sizeof(HTTP) - 1U) == 0;
}

static mano_status_t append_markup_folded(mano_text_builder_t *out,
                                          const char *line, size_t size);

// Renders the inline link at `index` as its label plus the target in
// parentheses when the target is an http(s) URL. Reports `matched` and advances
// `index` past the link when the text there is a complete `[label](target)`.
static mano_status_t append_link_folded(mano_text_builder_t *out,
                                        const char *line, size_t size,
                                        size_t *index, bool *matched) {
    *matched = false;

    const char *close = memchr(line + *index + 1U, ']', size - *index - 1U);

    if (close == NULL) {
        return MANO_OK;
    }

    const size_t close_at = (size_t)(close - line);

    if (close_at + 1U >= size || line[close_at + 1U] != '(') {
        return MANO_OK;
    }

    const char *end = memchr(line + close_at + 2U, ')', size - close_at - 2U);

    if (end == NULL) {
        return MANO_OK;
    }

    const size_t end_at = (size_t)(end - line);

    mano_status_t status =
        append_markup_folded(out, line + *index + 1U, close_at - *index - 1U);

    if (status == MANO_OK &&
        is_web_target(line + close_at + 2U, end_at - close_at - 2U)) {
        status = mano_text_builder_append_cstr(out, " (");

        if (status == MANO_OK) {
            status = mano_text_builder_append(out, line + close_at + 2U,
                                              end_at - close_at - 2U);
        }

        if (status == MANO_OK) {
            status = mano_text_builder_push(out, ')');
        }
    }

    if (status == MANO_OK) {
        *index = end_at + 1U;
        *matched = true;
    }

    return status;
}

static mano_status_t append_markup_folded(mano_text_builder_t *out,
                                          const char *line, size_t size) {
    size_t index = 0U;

    while (index < size) {
        const char character = line[index];

        if (character == '`') {
            ++index;
            continue;
        }

        if (character == '*' && index + 1U < size && line[index + 1U] == '*') {
            index += 2U;
            continue;
        }

        if (character == '[') {
            bool matched = false;

            const mano_status_t status =
                append_link_folded(out, line, size, &index, &matched);

            if (status != MANO_OK) {
                return status;
            }

            if (matched) {
                continue;
            }
        }

        const mano_status_t status = mano_text_builder_push(out, character);

        if (status != MANO_OK) {
            return status;
        }

        ++index;
    }

    return MANO_OK;
}

// Collects the lines of one paragraph and emits paragraphs separated by a blank
// line, so a wrapped line joins its predecessor with one space.
typedef struct paragraph_stream {
    mano_text_builder_t *out;
    mano_text_builder_t paragraph;
    bool started;
} paragraph_stream;

static void paragraph_stream_init(paragraph_stream *stream,
                                  mano_text_builder_t *out) {
    stream->out = out;
    mano_text_builder_init(&stream->paragraph);
    stream->started = false;
}

static void paragraph_stream_release(paragraph_stream *stream) {
    mano_text_builder_release(&stream->paragraph);
}

// Emits `block` as its own paragraph; an empty block emits nothing.
static mano_status_t stream_emit(paragraph_stream *stream, const char *block,
                                 size_t size) {
    if (size == 0U) {
        return MANO_OK;
    }

    mano_status_t status = MANO_OK;

    if (stream->started) {
        status = mano_text_builder_append_cstr(stream->out, PARAGRAPH_BREAK);
    }

    if (status == MANO_OK) {
        status = mano_text_builder_append(stream->out, block, size);
    }

    if (status == MANO_OK) {
        stream->started = true;
    }

    return status;
}

static mano_status_t stream_flush(paragraph_stream *stream) {
    const mano_status_t status =
        stream_emit(stream, mano_text_builder_text(&stream->paragraph),
                    mano_text_builder_size(&stream->paragraph));

    mano_text_builder_clear(&stream->paragraph);
    return status;
}

// Emits `block` as its own paragraph after finishing the pending one.
static mano_status_t stream_emit_block(paragraph_stream *stream,
                                       const char *block, size_t size) {
    mano_status_t status = stream_flush(stream);

    if (status == MANO_OK) {
        status = stream_emit(stream, block, size);
    }

    return status;
}

static mano_status_t stream_add_plain(paragraph_stream *stream,
                                      const char *line, size_t size) {
    mano_status_t status = MANO_OK;

    if (mano_text_builder_size(&stream->paragraph) > 0U) {
        status = mano_text_builder_push(&stream->paragraph, ' ');
    }

    if (status == MANO_OK) {
        status = mano_text_builder_append(&stream->paragraph, line, size);
    }

    return status;
}

static mano_status_t stream_add_markup(paragraph_stream *stream,
                                       const char *line, size_t size) {
    mano_status_t status = MANO_OK;

    if (mano_text_builder_size(&stream->paragraph) > 0U) {
        status = mano_text_builder_push(&stream->paragraph, ' ');
    }

    if (status == MANO_OK) {
        status = append_markup_folded(&stream->paragraph, line, size);
    }

    return status;
}

// The next line `[offset, line_end)` of `text` and the offset after its
// newline, or `size` when the line ends the text.
static void next_line(const char *text, size_t size, size_t offset,
                      size_t *line_start, size_t *line_size,
                      size_t *next_offset) {
    const char *break_at = memchr(text + offset, '\n', size - offset);

    const size_t line_end = break_at == NULL ? size : (size_t)(break_at - text);

    *next_offset = break_at == NULL ? size : line_end + 1U;
    *line_start = offset;
    *line_size = line_end - offset;
}

static mano_status_t append_reflowed(mano_text_builder_t *out, const char *text,
                                     size_t size) {
    paragraph_stream stream;
    paragraph_stream_init(&stream, out);

    mano_status_t status = MANO_OK;
    size_t offset = 0U;

    while (offset < size && status == MANO_OK) {
        size_t line_start = 0U;
        size_t line_size = 0U;
        size_t next = 0U;
        next_line(text, size, offset, &line_start, &line_size, &next);

        const char *line = text + line_start;
        trim_line(&line, &line_size);

        if (line_size == 0U || is_separator_line(line, line_size)) {
            status = stream_flush(&stream);

            if (status == MANO_OK && line_size > 0U) {
                status = stream_emit(&stream, line, line_size);
            }
        } else {
            status = stream_add_plain(&stream, line, line_size);
        }

        offset = next;
    }

    if (status == MANO_OK) {
        status = stream_flush(&stream);
    }

    paragraph_stream_release(&stream);
    return status;
}

static bool is_bullet_line(const char *line, size_t size) {
    return size >= 2U && (line[0] == '-' || line[0] == '*' || line[0] == '+') &&
           line[1] == ' ';
}

static mano_status_t fold_markdown_line(paragraph_stream *stream,
                                        const char *line, size_t size) {
    if (size == 0U) {
        return stream_flush(stream);
    }

    if (line[0] == '#') {
        size_t hashes = 0U;

        while (hashes < size && line[hashes] == '#') {
            ++hashes;
        }

        const char *heading_text = line + hashes;
        size_t heading_size = size - hashes;

        if (heading_size > 0U && heading_text[0] == ' ') {
            heading_text += 1;
            heading_size -= 1U;
        }

        mano_text_builder_t heading;
        mano_text_builder_init(&heading);

        mano_status_t status =
            append_markup_folded(&heading, heading_text, heading_size);

        if (status == MANO_OK) {
            status = stream_emit_block(stream, mano_text_builder_text(&heading),
                                       mano_text_builder_size(&heading));
        }

        mano_text_builder_release(&heading);
        return status;
    }

    if (is_bullet_line(line, size)) {
        mano_status_t status = stream_flush(stream);

        if (status != MANO_OK) {
            return status;
        }

        mano_text_builder_clear(&stream->paragraph);

        status =
            mano_text_builder_append_cstr(&stream->paragraph, BULLET_PREFIX);

        if (status != MANO_OK) {
            return status;
        }

        return append_markup_folded(&stream->paragraph, line + 2U, size - 2U);
    }

    if (line[0] == '>') {
        line += 1;
        size -= 1U;

        if (size > 0U && line[0] == ' ') {
            line += 1;
            size -= 1U;
        }
    }

    return stream_add_markup(stream, line, size);
}

static mano_status_t append_markdown_folded(mano_text_builder_t *out,
                                            const char *text, size_t size) {
    paragraph_stream stream;
    paragraph_stream_init(&stream, out);

    mano_status_t status = MANO_OK;
    size_t offset = 0U;

    while (offset < size && status == MANO_OK) {
        size_t line_start = 0U;
        size_t line_size = 0U;
        size_t next = 0U;
        next_line(text, size, offset, &line_start, &line_size, &next);

        const char *line = text + line_start;
        trim_line(&line, &line_size);

        status = fold_markdown_line(&stream, line, line_size);
        offset = next;
    }

    if (status == MANO_OK) {
        status = stream_flush(&stream);
    }

    paragraph_stream_release(&stream);
    return status;
}

// Folds `text` once, flattens Markdown when asked, then rejoins the hard wraps.
static mano_text_result_t format_folded(const char *text, size_t size,
                                        bool markdown) {
    mano_text_result_t result = {MANO_OK, NULL};

    if (text == NULL && size != 0U) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    if (size == 0U) {
        return mano_text_builder_finish(&(mano_text_builder_t){NULL, 0U, 0U});
    }

    mano_text_builder_t folded;
    mano_text_builder_init(&folded);

    mano_text_builder_t flattened;
    mano_text_builder_init(&flattened);

    mano_status_t status = append_folded(&folded, text, size);

    if (status == MANO_OK && markdown) {
        status =
            append_markdown_folded(&flattened, mano_text_builder_text(&folded),
                                   mano_text_builder_size(&folded));
    }

    mano_text_builder_t *source = markdown ? &flattened : &folded;

    mano_text_builder_t rendered;
    mano_text_builder_init(&rendered);

    if (status == MANO_OK) {
        status = append_reflowed(&rendered, mano_text_builder_text(source),
                                 mano_text_builder_size(source));
    }

    mano_text_builder_release(&folded);
    mano_text_builder_release(&flattened);

    if (status != MANO_OK) {
        mano_text_builder_release(&rendered);
        result.status = status;
        return result;
    }

    return mano_text_builder_finish(&rendered);
}

mano_text_result_t mano_about_document_format_license(const char *text,
                                                      size_t size) {
    return format_folded(text, size, false);
}

mano_text_result_t mano_about_document_format_markdown(const char *text,
                                                       size_t size) {
    return format_folded(text, size, true);
}
