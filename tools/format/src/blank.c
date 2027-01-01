#include "manotete/tools/format/blank.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
// MSVC deprecates the POSIX name of strdup.
#define mano_strdup _strdup
#else
#define mano_strdup strdup
#endif

#include "manotete/tools/format/text.h"

static const char *const MANO_DEFINITION_KEYWORDS[] = {"struct", "union",
                                                       "enum"};

static const char *const MANO_DEFINITION_LEADERS[] = {
    "const",  "static",    "inline",   "typedef",
    "extern", "constexpr", "restrict", "_Alignas"};

static const char MANO_FORMAT_OFF_MARKER[] = "clang-format off";

static const char MANO_FORMAT_ON_MARKER[] = "clang-format on";

static const char MANO_FROZEN_DIRECTIVE[] = "define";

// ---- line buffer ----

static bool buffer_reserve(mano_blank_line_buffer_t *buffer, size_t extra) {
    if (buffer->size + extra + 1U <= buffer->capacity) {
        return true;
    }

    size_t grown = buffer->capacity ? buffer->capacity : 32U;

    while (buffer->size + extra + 1U > grown) {
        grown *= 2U;
    }

    char *moved = realloc(buffer->data, grown);

    if (!moved) {
        return false;
    }

    buffer->data = moved;
    buffer->capacity = grown;
    return true;
}

void mano_blank_buffer_push(mano_blank_line_buffer_t *buffer, char ch) {
    if (!buffer_reserve(buffer, 1U)) {
        return;
    }

    buffer->data[buffer->size++] = ch;
    buffer->data[buffer->size] = '\0';
}

void mano_blank_buffer_push_spaces(mano_blank_line_buffer_t *buffer,
                                   size_t count) {
    if (!buffer_reserve(buffer, count)) {
        return;
    }

    memset(buffer->data + buffer->size, ' ', count);
    buffer->size += count;
    buffer->data[buffer->size] = '\0';
}

char *mano_blank_buffer_finish(mano_blank_line_buffer_t *buffer) {
    if (buffer->data == NULL) {
        buffer->data = mano_strdup("");
        buffer->size = 0;
        buffer->capacity = 1U;
    }

    buffer->data[buffer->size] = '\0';
    char *out = buffer->data;
    buffer->data = NULL;
    buffer->size = 0;
    buffer->capacity = 0;
    return out;
}

size_t mano_blank_mask_until(mano_blank_line_buffer_t *buffer, const char *line,
                             size_t index, const char *end, bool *closed) {
    *closed = false;
    const char *found = strstr(line + index, end);

    if (!found) {
        size_t remaining = strlen(line) - index;
        mano_blank_buffer_push_spaces(buffer, remaining);
        return strlen(line);
    }

    size_t upto = (size_t)(found - line) + strlen(end);
    mano_blank_buffer_push_spaces(buffer, upto - index);
    *closed = true;
    return upto;
}

size_t mano_blank_mask_quoted(mano_blank_line_buffer_t *buffer,
                              const char *line, size_t index, char quote,
                              bool *closed) {
    *closed = false;
    size_t position = index;
    size_t size = strlen(line);

    while (position < size) {
        char ch = line[position];

        if (ch == '\\') {
            size_t escape = size - position < 2U ? size - position : 2U;
            mano_blank_buffer_push_spaces(buffer, escape);
            position += 2U;
            continue;
        }

        mano_blank_buffer_push_spaces(buffer, 1U);
        position++;

        if (ch == quote) {
            *closed = true;
            return position;
        }
    }

    return position;
}

size_t mano_blank_identifier(const char *code, const char **word) {
    const char *cursor = code;

    while (isspace((unsigned char)*cursor)) {
        cursor++;
    }

    *word = cursor;
    size_t size = 0;

    while (isalnum((unsigned char)cursor[size]) || cursor[size] == '_' ||
           cursor[size] == '$') {
        size++;
    }

    return size;
}

bool mano_blank_identifier_in(const char *code, const char *const *words,
                              size_t count) {
    const char *word = NULL;
    size_t size = mano_blank_identifier(code, &word);

    if (size == 0U) {
        return false;
    }

    for (size_t index = 0; index < count; index++) {
        if (strlen(words[index]) == size &&
            memcmp(word, words[index], size) == 0) {
            return true;
        }
    }

    return false;
}

int mano_blank_bracket_change(const char *code) {
    int change = 0;

    for (; *code != '\0'; code++) {
        switch (*code) {
        case '(':
        case '[':
        case '{':
            change++;
            break;
        case ')':
        case ']':
        case '}':
            change--;
            break;
        default:
            break;
        }
    }

    return change;
}

void mano_blank_format_off_zones(char *const *lines, size_t count, bool *zone) {
    for (size_t index = 0; index < count; index++) {
        zone[index] = false;
    }

    size_t position = 0;

    while (position < count) {
        const char *comment = lines[position];

        while (isspace((unsigned char)*comment)) {
            comment++;
        }

        bool commented =
            strncmp(comment, "//", 2U) == 0 || strncmp(comment, "/*", 2U) == 0;

        if (!commented) {
            position++;
            continue;
        }

        // Trim the comment opener and the written decoration characters.
        const char *body = comment + 2U;

        while (*body == ' ' || *body == '\t' || *body == '/' || *body == '*') {
            body++;
        }

        size_t body_size = strlen(body);

        while (body_size > 0 &&
               (body[body_size - 1] == ' ' || body[body_size - 1] == '\t' ||
                body[body_size - 1] == '/' || body[body_size - 1] == '*')) {
            body_size--;
        }

        if (body_size != strlen(MANO_FORMAT_OFF_MARKER) ||
            memcmp(body, MANO_FORMAT_OFF_MARKER, body_size) != 0) {
            position++;
            continue;
        }

        while (position < count) {
            zone[position] = true;
            const char *closed = lines[position];

            while (isspace((unsigned char)*closed)) {
                closed++;
            }

            if (strncmp(closed, "//", 2U) == 0 ||
                strncmp(closed, "/*", 2U) == 0) {
                const char *on = closed + 2U;

                while (*on == ' ' || *on == '\t' || *on == '/' || *on == '*') {
                    on++;
                }

                size_t on_size = strlen(on);

                while (on_size > 0 &&
                       (on[on_size - 1] == ' ' || on[on_size - 1] == '\t' ||
                        on[on_size - 1] == '/' || on[on_size - 1] == '*')) {
                    on_size--;
                }

                if (on_size == strlen(MANO_FORMAT_ON_MARKER) &&
                    memcmp(on, MANO_FORMAT_ON_MARKER, on_size) == 0) {
                    break;
                }
            }

            position++;
        }

        position++;
    }
}

void mano_blank_frozen_directives(char *const *codes, size_t count,
                                  bool *frozen, bool *open_ends) {
    for (size_t index = 0; index < count; index++) {
        frozen[index] = false;
        open_ends[index] = false;
    }

    for (size_t index = 0; index < count; index++) {
        const char *code = codes[index];

        while (isspace((unsigned char)*code)) {
            code++;
        }

        if (*code != '#') {
            continue;
        }

        code++;

        while (isspace((unsigned char)*code)) {
            code++;
        }

        size_t size = strlen(MANO_FROZEN_DIRECTIVE);

        if (memcmp(code, MANO_FROZEN_DIRECTIVE, size) != 0) {
            continue;
        }

        // A word boundary must follow so "defined" does not match.
        char next = code[size];

        if (isalnum((unsigned char)next) || next == '_' || next == '$') {
            continue;
        }

        size_t last = index;
        int depth = 0;

        while (last < count - 1U) {
            depth += mano_blank_bracket_change(codes[last]);

            bool continues =
                depth > 0 || codes[last][strlen(codes[last]) - 1] == '\\';

            if (!continues) {
                break;
            }

            last++;
        }

        if (last == index) {
            continue;
        }

        for (size_t line = index + 1U; line <= last; line++) {
            frozen[line] = true;
        }

        for (size_t line = index; line < last; line++) {
            open_ends[line] = true;
        }
    }
}

void mano_blank_state_release(mano_blank_state_t *state) {
    for (size_t index = 0; index < state->line_count; index++) {
        free(state->lines[index]);
        free(state->codes[index]);
    }

    free(state->lines);
    free(state->codes);
    free(state->zone);
    free(state->frozen);
    free(state->open_ends);
    free(state->literal);
    memset(state, 0, sizeof(*state));
}

void mano_blank_blocks_release(mano_blank_blocks_t *blocks) {
    free(blocks->opens);
    free(blocks->closes);
    free(blocks->continuations);
    free(blocks->wraps);
    free(blocks->expr_edges);
    free(blocks->pairs);
    free(blocks->tight);
    free(blocks->braces);
    memset(blocks, 0, sizeof(*blocks));
}

// ---- per-line predicates ----

static bool line_is_blank(const mano_blank_state_t *state, size_t index) {
    return state->lines[index][strspn(state->lines[index], " \t\r\v\f")] ==
           '\0';
}

static bool line_is_code(const mano_blank_state_t *state, size_t index) {
    return state->codes[index][strspn(state->codes[index], " \t\r\v\f")] !=
           '\0';
}

static bool line_is_comment_only(const mano_blank_state_t *state,
                                 size_t index) {
    return state->lines[index][0] != '\0' && !line_is_blank(state, index) &&
           !line_is_code(state, index);
}

static bool line_is_doc_comment(const mano_blank_state_t *state, size_t index) {
    const char *line = state->lines[index];

    while (isspace((unsigned char)*line)) {
        line++;
    }

    for (size_t entry = 0; entry < state->doc_prefix_count; entry++) {
        size_t size = strlen(state->doc_prefixes[entry]);

        if (strncmp(line, state->doc_prefixes[entry], size) == 0) {
            return true;
        }
    }

    return false;
}

static ptrdiff_t prev_non_blank(const mano_blank_state_t *state, size_t index) {
    for (ptrdiff_t cursor = (ptrdiff_t)index - 1; cursor >= 0; cursor--) {
        if (!line_is_blank(state, (size_t)cursor)) {
            return cursor;
        }
    }

    return -1;
}

static ptrdiff_t next_non_blank(const mano_blank_state_t *state, size_t index) {
    for (size_t cursor = index + 1U; cursor < state->line_count; cursor++) {
        if (!line_is_blank(state, cursor)) {
            return (ptrdiff_t)cursor;
        }
    }

    return -1;
}

static bool leads_comment(const mano_blank_state_t *state, size_t index) {
    return !state->literal[index] && line_is_comment_only(state, index);
}

// ---- unit building ----

static bool word_matches(const char *word, size_t size, const char *candidate) {
    return strlen(candidate) == size && memcmp(word, candidate, size) == 0;
}

static bool identifier_matches(const char *word, size_t size,
                               const char *const *words, size_t count) {
    for (size_t index = 0; index < count; index++) {
        if (word_matches(word, size, words[index])) {
            return true;
        }
    }

    return false;
}

static bool is_definition(const mano_blank_state_t *state, size_t start,
                          size_t end) {
    const char *code = state->codes[start];

    while (isspace((unsigned char)*code)) {
        code++;
    }

    if (*code == '{') {
        return false;
    }

    for (size_t index = start; index <= end; index++) {
        if (mano_blank_identifier_in(state->codes[index],
                                     MANO_DEFINITION_KEYWORDS, 3U)) {
            return true;
        }

        const char *word = NULL;
        size_t size = mano_blank_identifier(state->codes[index], &word);

        if (size != 0U &&
            !identifier_matches(word, size, MANO_DEFINITION_LEADERS,
                                sizeof(MANO_DEFINITION_LEADERS) /
                                    sizeof(char *))) {
            return false;
        }
    }

    return false;
}

mano_blank_unit_t mano_blank_build_unit(const mano_blank_state_t *state,
                                        size_t start, size_t end,
                                        int definition) {
    mano_blank_unit_t unit;
    unit.start = start;
    unit.end = end;
    unit.head = start;
    unit.doc = false;

    while (unit.head > 0U && leads_comment(state, unit.head - 1U)) {
        unit.head--;
        unit.doc = unit.doc || line_is_doc_comment(state, unit.head);
    }

    unit.definition =
        definition < 0 ? is_definition(state, start, end) : definition != 0;

    return unit;
}

bool mano_blank_block_top(const mano_blank_state_t *state,
                          const mano_blank_blocks_t *blocks, size_t index) {
    (void)state;
    return blocks->opens[index] != MANO_BLANK_KIND_NONE;
}

bool mano_blank_block_tail(const mano_blank_state_t *state,
                           const mano_blank_blocks_t *blocks, size_t index) {
    (void)state;
    return blocks->closes[index] != MANO_BLANK_KIND_NONE;
}

bool mano_blank_block_open_edge(const mano_blank_state_t *state,
                                const mano_blank_blocks_t *blocks,
                                size_t index) {
    (void)state;
    return blocks->opens[index] == MANO_BLANK_KIND_STATEMENT;
}

bool mano_blank_block_close_edge(const mano_blank_state_t *state,
                                 const mano_blank_blocks_t *blocks,
                                 size_t index) {
    (void)state;
    return blocks->closes[index] == MANO_BLANK_KIND_STATEMENT;
}

// ---- planning ----

static bool unit_locked(const mano_blank_state_t *state,
                        const mano_blank_unit_t *unit) {
    for (size_t index = unit->head; index <= unit->end; index++) {
        if (state->zone[index]) {
            return true;
        }
    }

    return false;
}

static bool locked_between(const mano_blank_state_t *state, size_t first,
                           size_t second) {
    if (state->zone[first] || state->zone[second]) {
        return true;
    }

    return state->frozen[second] || state->open_ends[first];
}

static bool statement_gap(const mano_blank_state_t *state,
                          const mano_blank_blocks_t *blocks,
                          const mano_blank_rules_t *rules, size_t first,
                          size_t second) {
    bool protected_gap =
        rules->row_gap != NULL && rules->row_gap(state, blocks, first, second);

    return blocks->expr_edges[first] && !protected_gap;
}

static void blank_run_deletions(const mano_blank_state_t *state,
                                const bool *inserts,
                                const mano_blank_blocks_t *blocks,
                                const mano_blank_rules_t *rules,
                                const mano_blank_range_t *flat,
                                size_t flat_count, bool *deletes) {
    size_t index = 0;

    while (index < state->line_count) {
        if (!line_is_blank(state, index)) {
            index++;
            continue;
        }

        size_t run_start = index;

        while (index < state->line_count && line_is_blank(state, index)) {
            index++;
        }

        ptrdiff_t previous = prev_non_blank(state, run_start);
        ptrdiff_t following = next_non_blank(state, index - 1U);

        if (previous < 0 || following < 0 || inserts[following]) {
            continue;
        }

        bool protected_run = false;

        for (size_t line = run_start; line < index; line++) {
            if (state->zone[line] || state->frozen[line]) {
                protected_run = true;
                break;
            }
        }

        if (protected_run ||
            locked_between(state, (size_t)previous, (size_t)following)) {
            continue;
        }

        bool in_tight = false;

        for (size_t entry = 0; entry < blocks->tight_count; entry++) {
            if (blocks->tight[entry].first < (size_t)previous &&
                (size_t)following < blocks->tight[entry].last) {
                in_tight = true;
                break;
            }
        }

        bool in_flat = false;

        for (size_t entry = 0; entry < flat_count; entry++) {
            if (flat[entry].first <= (size_t)previous &&
                (size_t)following <= flat[entry].last) {
                in_flat = true;
                break;
            }
        }

        if (blocks->continuations[previous] ||
            (rules->open_edge != NULL &&
             rules->open_edge(state, blocks, (size_t)previous)) ||
            (rules->close_edge != NULL &&
             rules->close_edge(state, blocks, (size_t)following)) ||
            in_tight || in_flat ||
            (rules->list_gap != NULL &&
             rules->list_gap(state, blocks, (size_t)previous,
                             (size_t)following))) {
            for (size_t line = run_start; line < index; line++) {
                deletes[line] = true;
            }
        }
    }
}

static void plan_blank_lines(const mano_blank_state_t *state,
                             const mano_blank_unit_t *units, size_t unit_count,
                             const mano_blank_blocks_t *blocks,
                             const mano_blank_rules_t *rules, bool *inserts,
                             bool *deletes) {
    for (size_t entry = 0; entry < unit_count; entry++) {
        const mano_blank_unit_t *unit = &units[entry];
        bool multiline = unit->end > unit->start || unit->doc;

        if (!multiline || unit->definition || unit_locked(state, unit)) {
            continue;
        }

        ptrdiff_t above = prev_non_blank(state, unit->head);
        ptrdiff_t below = next_non_blank(state, unit->end);

        if (above >= 0 && !locked_between(state, (size_t)above, unit->head) &&
            !rules->top(state, blocks, (size_t)above) &&
            !(rules->list_gap != NULL &&
              rules->list_gap(state, blocks, (size_t)above, unit->head)) &&
            !statement_gap(state, blocks, rules, (size_t)above, unit->head)) {
            inserts[unit->head] = true;
        }

        if (below >= 0 && !locked_between(state, unit->end, (size_t)below) &&
            !rules->tail(state, blocks, (size_t)below) &&
            !rules->top(state, blocks, unit->end) &&
            !(rules->list_gap != NULL &&
              rules->list_gap(state, blocks, unit->end, (size_t)below)) &&
            !statement_gap(state, blocks, rules, unit->end, (size_t)below)) {
            inserts[(size_t)below] = true;
        }
    }

    mano_blank_range_t *flat = NULL;
    size_t flat_count = 0;

    if (rules->flat_bodies != NULL) {
        rules->flat_bodies(state, units, unit_count, blocks, inserts, &flat,
                           &flat_count);
    }

    blank_run_deletions(state, inserts, blocks, rules, flat, flat_count,
                        deletes);

    for (size_t entry = 0; entry < flat_count; entry++) {
        (void)flat[entry];
    }

    free(flat);
}

static mano_status_t build_lines(const mano_blank_state_t *state,
                                 const bool *inserts, const bool *deletes,
                                 char **out_text) {
    bool carriage_used = false;

    for (size_t index = 0; index < state->line_count; index++) {
        size_t size = strlen(state->lines[index]);

        if (size > 0U && state->lines[index][size - 1U] == '\r') {
            carriage_used = true;
            break;
        }
    }

    size_t total = 0;

    for (size_t index = 0; index < state->line_count; index++) {
        if (deletes[index]) {
            continue;
        }

        if (inserts[index] &&
            (index == 0U || !line_is_blank(state, index - 1U))) {
            total += 1U;
        }

        total += strlen(state->lines[index]) + 1U;
    }

    char *out = malloc(total + 1U);

    if (!out) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    size_t used = 0;

    for (size_t index = 0; index < state->line_count; index++) {
        if (deletes[index]) {
            continue;
        }

        if (index > 0U) {
            out[used++] = '\n';
        }

        if (inserts[index] &&
            (index == 0U || !line_is_blank(state, index - 1U))) {
            if (carriage_used) {
                out[used++] = '\r';
            }
        }

        size_t size = strlen(state->lines[index]);
        memcpy(out + used, state->lines[index], size);
        used += size;
    }

    out[used] = '\0';
    *out_text = out;
    return MANO_OK;
}

mano_status_t mano_blank_apply(const char *text,
                               const mano_blank_rules_t *rules,
                               char **out_text) {
    *out_text = NULL;
    mano_blank_state_t state;
    memset(&state, 0, sizeof(state));
    mano_status_t status = rules->read(text, &state);

    if (status != MANO_OK) {
        mano_blank_state_release(&state);
        return status;
    }

    mano_blank_unit_t *units = NULL;
    size_t unit_count = 0;
    mano_blank_blocks_t blocks;
    memset(&blocks, 0, sizeof(blocks));
    status = rules->units(&state, &units, &unit_count, &blocks);

    if (status != MANO_OK) {
        free(units);
        mano_blank_blocks_release(&blocks);
        mano_blank_state_release(&state);
        return status;
    }

    bool *inserts = calloc(state.line_count, sizeof(bool));
    bool *deletes = calloc(state.line_count, sizeof(bool));
    mano_status_t result = MANO_ERROR_OUT_OF_MEMORY;

    if (inserts && deletes) {
        plan_blank_lines(&state, units, unit_count, &blocks, rules, inserts,
                         deletes);

        result = build_lines(&state, inserts, deletes, out_text);
    }

    free(inserts);
    free(deletes);
    free(units);
    mano_blank_blocks_release(&blocks);
    mano_blank_state_release(&state);
    return result;
}
