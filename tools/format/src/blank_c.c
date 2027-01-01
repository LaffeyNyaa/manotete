#include "manotete/tools/format/blank_c.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/tools/format/blank.h"
#include "manotete/tools/format/text.h"

static const char *const MANO_DOC_PREFIXES[] = {"///", "//!", "/**"};

static const char *const MANO_PREPROCESSOR_OPENERS[] = {"if", "ifdef",
                                                        "ifndef"};

static const char *const MANO_PREPROCESSOR_BRANCHES[] = {"else", "elif"};

static const char *const MANO_PREPROCESSOR_CLOSER = "endif";

static const char *const MANO_TOP_KEYWORDS[] = {"else", "do"};

static const char *const MANO_LABEL_KEYWORDS[] = {"case", "default"};

static const char *const MANO_CHAIN_KEYWORDS[] = {"else", "while"};

static const char *const MANO_CONTINUATION_TOKENS[] = {
    "&&", "||", "->", "+", "-", "*", "/", "%", "=", "?", "&", "|", "^"};

// Masking states.
typedef enum {
    C_MASK_CODE,
    C_MASK_BLOCK,
    C_MASK_STRING,
    C_MASK_CHAR
} c_mask_state_t;

typedef struct {
    char *delims; // '(' '[' '{' 'E' (expression brace) 'L' (list brace)
    size_t *delim_lines;
    size_t delim_count;
    size_t delim_capacity;
    ptrdiff_t *pending; // statement start per block depth, -1 when none
    size_t pending_count;
    size_t pending_capacity;
    size_t *closed_at; // per block depth, SIZE_MAX when unset
    size_t closed_count;
    size_t closed_capacity;
    size_t *regions; // open #if regions
    size_t region_count;
    size_t region_capacity;
    mano_blank_range_t *spans; // statement spans awaiting their unit
    size_t span_count;
    size_t span_capacity;
    unsigned char *frames; // block kind per open body
    size_t frame_count;
    size_t frame_capacity;
    size_t *body_lines; // open-body open line per body
    bool *body_functions;
    size_t body_count;
    size_t body_capacity;
    mano_blank_blocks_t *blocks;
} c_cursor_t;

// ---- small helpers ----

static bool code_line_nonempty(const char *code) {
    return code[strspn(code, " \t\r\v\f")] != '\0';
}

static bool is_preprocessor(const char *code) {
    while (isspace((unsigned char)*code)) {
        code++;
    }

    return *code == '#';
}

static bool word_in(const char *code, const char *const *words, size_t count) {
    return mano_blank_identifier_in(code, words, count);
}

static bool preprocessor_name_in(const char *code, const char *const *words,
                                 size_t count) {
    code++; // the '#'

    while (isspace((unsigned char)*code)) {
        code++;
    }

    return mano_blank_identifier_in(code, words, count);
}

static bool preprocessor_name_is(const char *code, const char *word) {
    code++;

    while (isspace((unsigned char)*code)) {
        code++;
    }

    const char *identifier = NULL;
    size_t size = mano_blank_identifier(code, &identifier);
    return size == strlen(word) && memcmp(identifier, word, size) == 0;
}

static bool opens_block(const char *code) {
    size_t size = strlen(code);

    while (size > 0U && isspace((unsigned char)code[size - 1U])) {
        size--;
    }

    return size > 0U && code[size - 1U] == '{';
}

static bool closes_block(const char *code) {
    const char *cursor = code;

    while (isspace((unsigned char)*cursor)) {
        cursor++;
    }

    return cursor[0] == '}' ||
           (cursor[0] == 'e' && strncmp(cursor, "else", 4U) == 0);
}

static bool is_label(const char *code) {
    return word_in(code, MANO_LABEL_KEYWORDS, 2U);
}

static bool is_digit_separator(const char *line, size_t index) {
    static const char RUN[] = "0123456789abcdefABCDEFxX'";
    static const char PREFIXES[] = "uUL";

    size_t start = index;

    while (start > 0U && strchr(RUN, line[start - 1U]) != NULL) {
        start--;
    }

    if (start == index || !isdigit((unsigned char)line[start])) {
        return false;
    }

    return start == 0U || strchr(PREFIXES, line[start - 1U]) == NULL;
}

static size_t body_tail_depth(const c_cursor_t *cursor) {
    size_t depth = cursor->delim_count;

    while (depth > 0U && cursor->delims[depth - 1U] != '{') {
        depth--;
    }

    return depth;
}

// ---- dynamic pushes ----

#define DEFINE_PUSH(name, type)                                                \
    static mano_status_t push_##name(type **items, size_t *count,              \
                                     size_t *capacity, type value) {           \
        if (*count == *capacity) {                                             \
            size_t grown = *capacity ? *capacity * 2U : 8U;                    \
            type *moved = realloc(*items, grown * sizeof(type));               \
            if (!moved) {                                                      \
                return MANO_ERROR_OUT_OF_MEMORY;                               \
            }                                                                  \
            *items = moved;                                                    \
            *capacity = grown;                                                 \
        }                                                                      \
        (*items)[(*count)++] = value;                                          \
        return MANO_OK;                                                        \
    }

DEFINE_PUSH(char_p, char)
DEFINE_PUSH(size_p, size_t)
DEFINE_PUSH(diff_p, ptrdiff_t)
DEFINE_PUSH(range_p, mano_blank_range_t)
DEFINE_PUSH(byte_p, unsigned char)
DEFINE_PUSH(bool_p, bool)
DEFINE_PUSH(pair_p, mano_blank_pair_t)

static mano_status_t span_append(c_cursor_t *cursor, size_t start, size_t end) {
    mano_blank_range_t span;
    span.first = start;
    span.last = end;

    return push_range_p(&cursor->spans, &cursor->span_count,
                        &cursor->span_capacity, span);
}

// ---- masking ----

static int c_enter_construct(const char *line, size_t index,
                             mano_blank_line_buffer_t *buffer,
                             size_t *new_index) {
    size_t size = strlen(line);

    if (strncmp(line + index, "//", 2U) == 0) {
        mano_blank_buffer_push_spaces(buffer, size - index);
        *new_index = size;
        return C_MASK_CODE;
    }

    if (strncmp(line + index, "/*", 2U) == 0) {
        mano_blank_buffer_push_spaces(buffer, 2U);
        *new_index = index + 2U;
        return C_MASK_BLOCK;
    }

    char ch = line[index];

    if (ch == '"') {
        mano_blank_buffer_push_spaces(buffer, 1U);
        *new_index = index + 1U;
        return C_MASK_STRING;
    }

    if (ch == '\'') {
        if (is_digit_separator(line, index)) {
            mano_blank_buffer_push(buffer, ch);
            *new_index = index + 1U;
            return C_MASK_CODE;
        }

        mano_blank_buffer_push_spaces(buffer, 1U);
        *new_index = index + 1U;
        return C_MASK_CHAR;
    }

    mano_blank_buffer_push(buffer, ch);
    *new_index = index + 1U;
    return C_MASK_CODE;
}

static mano_status_t mask_code_lines(char *const *lines, size_t count,
                                     char **codes, bool *frozen,
                                     bool *open_ends) {
    int state = C_MASK_CODE;
    mano_status_t status = MANO_OK;
    mano_blank_line_buffer_t buffer;
    memset(&buffer, 0, sizeof(buffer));

    for (size_t index = 0; index < count; index++) {
        const char *line = lines[index];
        size_t size = strlen(line);
        bool interior = state == C_MASK_BLOCK;

        if (state == C_MASK_STRING || state == C_MASK_CHAR) {
            state = C_MASK_CODE;
        }

        buffer.size = 0;

        if (buffer.data != NULL) {
            buffer.data[0] = '\0';
        }

        size_t position = 0;

        while (position < size && status == MANO_OK) {
            if (state == C_MASK_CODE) {
                state = c_enter_construct(line, position, &buffer, &position);
            } else if (state == C_MASK_BLOCK) {
                bool closed = false;

                position = mano_blank_mask_until(&buffer, line, position, "*/",
                                                 &closed);

                if (closed) {
                    state = C_MASK_CODE;
                }
            } else {
                bool closed = false;

                position = mano_blank_mask_quoted(
                    &buffer, line, position,
                    state == C_MASK_STRING ? '"' : '\'', &closed);

                state = C_MASK_CODE;
            }
        }

        if (interior) {
            frozen[index] = true;
        }

        if (state == C_MASK_BLOCK) {
            open_ends[index] = true;
        }

        if (status == MANO_OK) {
            codes[index] = mano_blank_buffer_finish(&buffer);

            if (!codes[index]) {
                status = MANO_ERROR_OUT_OF_MEMORY;
            }
        }
    }

    free(buffer.data);
    return status;
}

// ---- hooks ----

static bool c_top(const mano_blank_state_t *state,
                  const mano_blank_blocks_t *blocks, size_t index) {
    (void)blocks;
    const char *code = state->codes[index];

    if (opens_block(code) || is_label(code)) {
        return true;
    }

    if (is_preprocessor(code)) {
        return preprocessor_name_in(code, MANO_PREPROCESSOR_OPENERS, 3U) ||
               preprocessor_name_in(code, MANO_PREPROCESSOR_BRANCHES, 2U);
    }

    const char *cursor = code;

    while (isspace((unsigned char)*cursor)) {
        cursor++;
    }

    return strcmp(cursor, "else") == 0 || strcmp(cursor, "do") == 0;
}

static bool c_tail(const mano_blank_state_t *state,
                   const mano_blank_blocks_t *blocks, size_t index) {
    (void)blocks;
    const char *code = state->codes[index];

    if (closes_block(code) || is_label(code)) {
        return true;
    }

    if (!is_preprocessor(code)) {
        return false;
    }

    return preprocessor_name_in(code, MANO_PREPROCESSOR_OPENERS, 3U) ||
           preprocessor_name_in(code, MANO_PREPROCESSOR_BRANCHES, 2U) ||
           preprocessor_name_is(code, MANO_PREPROCESSOR_CLOSER);
}

static bool c_open_edge(const mano_blank_state_t *state,
                        const mano_blank_blocks_t *blocks, size_t index) {
    return blocks->opens[index] == MANO_BLANK_KIND_STATEMENT &&
           opens_block(state->codes[index]);
}

static bool c_close_edge(const mano_blank_state_t *state,
                         const mano_blank_blocks_t *blocks, size_t index) {
    return blocks->closes[index] == MANO_BLANK_KIND_STATEMENT &&
           closes_block(state->codes[index]);
}

static const mano_blank_range_t *
enclosing_list(const mano_blank_blocks_t *blocks, size_t previous,
               size_t following) {
    const mano_blank_range_t *best = NULL;

    for (size_t entry = 0; entry < blocks->braces_count; entry++) {
        const mano_blank_range_t *span = &blocks->braces[entry];

        if (span->first > previous || following > span->last) {
            continue;
        }

        // The deepest list is the one with the greatest start, breaking ties on
        // the smallest end.
        if (!best || span->first > best->first ||
            (span->first == best->first && span->last < best->last)) {
            best = span;
        }
    }

    return best;
}

static bool in_hosted_body(const mano_blank_blocks_t *blocks,
                           const mano_blank_range_t *span, size_t previous,
                           size_t following) {
    for (size_t entry = 0; entry < blocks->pair_count; entry++) {
        size_t start = blocks->pairs[entry].open;
        size_t end = blocks->pairs[entry].close;

        if (span->first <= start && start < previous && following < end &&
            end <= span->last) {
            return true;
        }
    }

    return false;
}

static bool is_list_row(const mano_blank_state_t *state,
                        const mano_blank_blocks_t *blocks,
                        const mano_blank_range_t *span, size_t index) {
    if (!(span->first < index && index < span->last) || blocks->wraps[index]) {
        return false;
    }

    if (code_line_nonempty(state->codes[index])) {
        return true;
    }

    const char *written = state->lines[index];

    while (isspace((unsigned char)*written)) {
        written++;
    }

    if (*written == '\0') {
        return false;
    }

    // Comment lines belong to the line under them and stay non-rows.
    return !(strncmp(written, "//", 2U) == 0 ||
             strncmp(written, "/*", 2U) == 0 || written[0] == '*');
}

static bool c_row_gap(const mano_blank_state_t *state,
                      const mano_blank_blocks_t *blocks, size_t previous,
                      size_t following) {
    const mano_blank_range_t *span =
        enclosing_list(blocks, previous, following);

    if (!span || in_hosted_body(blocks, span, previous, following)) {
        return false;
    }

    // A list wrapped in a deeper list is one element of the deeper one.
    for (size_t entry = 0; entry < blocks->braces_count; entry++) {
        const mano_blank_range_t *outer = &blocks->braces[entry];

        if (outer->first < span->first && span->last < outer->last) {
            return false;
        }
    }

    return is_list_row(state, blocks, span, previous) &&
           is_list_row(state, blocks, span, following);
}

static bool c_list_gap(const mano_blank_state_t *state,
                       const mano_blank_blocks_t *blocks, size_t previous,
                       size_t following) {
    const mano_blank_range_t *span =
        enclosing_list(blocks, previous, following);

    if (!span || in_hosted_body(blocks, span, previous, following)) {
        return false;
    }

    return !c_row_gap(state, blocks, previous, following);
}

// ---- scanning ----

static void open_statement(c_cursor_t *cursor, size_t index) {
    size_t depth = cursor->pending_count - 1U;

    if (cursor->pending[depth] < 0 && cursor->closed_at[depth] != index) {
        cursor->pending[depth] = (ptrdiff_t)index;
    }
}

static void close_statement(c_cursor_t *cursor, size_t depth, size_t index,
                            bool mark) {
    if (mark) {
        cursor->closed_at[depth] = index;
    }

    ptrdiff_t start = cursor->pending[depth];

    if (start < 0) {
        return;
    }

    (void)span_append(cursor, (size_t)start, index);
    cursor->pending[depth] = -1;
}

static mano_status_t grow_pair(void **first, void **second, size_t count,
                               size_t *capacity, size_t first_size,
                               size_t second_size) {
    if (count < *capacity) {
        return MANO_OK;
    }

    size_t grown = *capacity ? *capacity * 2U : 8U;
    void *moved_first = realloc(*first, grown * first_size);
    void *moved_second = realloc(*second, grown * second_size);

    if (!moved_first || !moved_second) {
        free(moved_first);
        free(moved_second);
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    *first = moved_first;
    *second = moved_second;
    *capacity = grown;
    return MANO_OK;
}

// The delim and line stacks are parallel, so they grow and append together.
static mano_status_t push_delim(c_cursor_t *cursor, char delim, size_t index) {
    mano_status_t status =
        grow_pair((void **)&cursor->delims, (void **)&cursor->delim_lines,
                  cursor->delim_count, &cursor->delim_capacity, sizeof(char),
                  sizeof(size_t));

    if (status != MANO_OK) {
        return status;
    }

    cursor->delims[cursor->delim_count] = delim;
    cursor->delim_lines[cursor->delim_count] = index;
    cursor->delim_count++;
    return MANO_OK;
}

static void pop_delim(c_cursor_t *cursor, size_t index) {
    char delim = cursor->delims[--cursor->delim_count];
    size_t opened = cursor->delim_lines[cursor->delim_count];

    if (delim == '{' || opened >= index) {
        return;
    }

    cursor->blocks->wraps[opened] = true;
    cursor->blocks->wraps[index] = true;

    if (delim == 'L') {
        mano_blank_range_t span;
        span.first = opened;
        span.last = index;

        push_range_p(&cursor->blocks->braces, &cursor->blocks->braces_count,
                     &cursor->blocks->braces_capacity, span);
    }
}

static bool line_continues(const c_cursor_t *cursor, const char *code) {
    if (cursor->pending[cursor->pending_count - 1U] < 0) {
        return false;
    }

    size_t depth = body_tail_depth(cursor);

    for (size_t entry = depth; entry < cursor->delim_count; entry++) {
        char delim = cursor->delims[entry];

        if (delim == 'E' || delim == 'L') {
            return false;
        }
    }

    for (size_t entry = depth; entry < cursor->delim_count; entry++) {
        if (cursor->delims[entry] != '{') {
            return true;
        }
    }

    size_t size = strlen(code);

    while (size > 0U && isspace((unsigned char)code[size - 1U])) {
        size--;
    }

    for (size_t entry = 0;
         entry < sizeof(MANO_CONTINUATION_TOKENS) / sizeof(char *); entry++) {
        size_t token = strlen(MANO_CONTINUATION_TOKENS[entry]);

        if (size >= token &&
            memcmp(code + size - token, MANO_CONTINUATION_TOKENS[entry],
                   token) == 0) {
            return true;
        }
    }

    return false;
}

// \b(else|do)\b|[)\]}]$ written out: a closing bracket, or the words else/do at
// the end with a word boundary before them.
static bool brace_body_before(const char *code, size_t before_length) {
    if (before_length == 0U) {
        return false;
    }

    char last = code[before_length - 1U];

    if (last == ')' || last == ']' || last == '}') {
        return true;
    }

    bool word_before = (before_length > 4U &&
                        !isalnum((unsigned char)code[before_length - 5U]) &&
                        !strchr("_$", code[before_length - 5U]));

    if (before_length >= 4U &&
        memcmp(code + before_length - 4U, "else", 4U) == 0 &&
        (before_length == 4U || word_before)) {
        return true;
    }

    if (before_length >= 2U &&
        memcmp(code + before_length - 2U, "do", 2U) == 0 &&
        (before_length == 2U || word_before)) {
        return true;
    }

    return false;
}

// [=,]|\breturn\b$
static bool brace_list_before(const char *code, size_t before_length) {
    if (before_length == 0U) {
        return false;
    }

    char last = code[before_length - 1U];

    if (last == '=' || last == ',') {
        return true;
    }

    bool word_before = (before_length > 6U &&
                        !isalnum((unsigned char)code[before_length - 7U]) &&
                        !strchr("_$", code[before_length - 7U]));

    return before_length >= 6U &&
           memcmp(code + before_length - 6U, "return", 6U) == 0 &&
           (before_length == 6U || word_before);
}

static bool is_braced_list_lead(const char *code, size_t raw_length) {
    size_t before_length = raw_length;

    while (before_length > 0U &&
           isspace((unsigned char)code[before_length - 1U])) {
        before_length--;
    }

    if (before_length == 0U) {
        return false;
    }

    if (before_length == raw_length) {
        char last = code[before_length - 1U];
        return last != ')' && last != ']';
    }

    return brace_list_before(code, before_length);
}

static bool is_block_brace(const mano_blank_state_t *state, size_t index,
                           size_t position, const c_cursor_t *cursor) {
    const char *code = state->codes[index];

    size_t code_end = strlen(code);

    while (code_end > 0U && isspace((unsigned char)code[code_end - 1U])) {
        code_end--;
    }

    if (code_end == 0U || code[code_end - 1U] != '{') {
        size_t before_length = position;

        while (before_length > 0U &&
               isspace((unsigned char)code[before_length - 1U])) {
            before_length--;
        }

        return brace_body_before(code, before_length);
    }

    if (is_braced_list_lead(code, position)) {
        return false;
    }

    size_t before_length = position;

    while (before_length > 0U &&
           isspace((unsigned char)code[before_length - 1U])) {
        before_length--;
    }

    if (before_length > 0U && brace_body_before(code, before_length)) {
        return true;
    }

    size_t depth = body_tail_depth(cursor);

    for (size_t entry = depth; entry < cursor->delim_count; entry++) {
        if (cursor->delims[entry] != '{') {
            return false;
        }
    }

    return true;
}

static bool is_scope_brace(const mano_blank_state_t *state, size_t index) {
    const char *code = state->codes[index];

    while (isspace((unsigned char)*code)) {
        code++;
    }

    return code[0] == '{' && code[1] == '\0';
}

static bool is_list_brace(const mano_blank_state_t *state, size_t index,
                          size_t position, const c_cursor_t *cursor) {
    const char *code = state->codes[index];

    if (is_braced_list_lead(code, position)) {
        return true;
    }

    size_t before_length = position;

    while (before_length > 0U &&
           isspace((unsigned char)code[before_length - 1U])) {
        before_length--;
    }

    if (before_length > 0U) {
        return false;
    }

    if (cursor->delim_count == 0U) {
        return false;
    }

    char enclosing = cursor->delims[cursor->delim_count - 1U];
    return enclosing == 'L' || enclosing == '(' || enclosing == '[';
}

static unsigned char block_kind(const char *header) {
    static const char *const CONTROL_WORDS[] = {
        "if", "for", "while", "switch", "do", "else", "case", "default"};

    const char *cursor = header;

    while (*cursor != '\0') {
        if (!isalnum((unsigned char)*cursor) && *cursor != '_' &&
            *cursor != '$') {
            cursor++;
            continue;
        }

        size_t size = 0;

        while (isalnum((unsigned char)cursor[size]) || cursor[size] == '_' ||
               cursor[size] == '$') {
            size++;
        }

        for (size_t entry = 0; entry < 8U; entry++) {
            if (strlen(CONTROL_WORDS[entry]) == size &&
                memcmp(cursor, CONTROL_WORDS[entry], size) == 0) {
                return MANO_BLANK_KIND_STATEMENT;
            }
        }

        cursor += size;
    }

    return MANO_BLANK_KIND_DEFINITION;
}

static char *join_codes(const mano_blank_state_t *state, size_t start,
                        size_t end) {
    size_t total = 1U;

    for (size_t index = start; index <= end; index++) {
        total += strlen(state->codes[index]) + 1U;
    }

    char *header = malloc(total);

    if (!header) {
        return NULL;
    }

    header[0] = '\0';
    size_t used = 0;

    for (size_t index = start; index <= end; index++) {
        if (index > start) {
            header[used++] = ' ';
        }

        size_t size = strlen(state->codes[index]);
        memcpy(header + used, state->codes[index], size);
        used += size;
    }

    header[used] = '\0';
    return header;
}

static mano_status_t scan_opener(const mano_blank_state_t *state, char opener,
                                 size_t index, size_t position,
                                 c_cursor_t *cursor) {
    if (opener != '{') {
        push_delim(cursor, opener, index);
        open_statement(cursor, index);
        return MANO_OK;
    }

    if (is_block_brace(state, index, position, cursor)) {
        push_delim(cursor, '{', index);

        bool scope = cursor->pending[cursor->pending_count - 1U] < 0 &&
                     is_scope_brace(state, index);

        if (scope) {
            open_statement(cursor, index);
        }

        ptrdiff_t head = cursor->pending[cursor->pending_count - 1U];
        size_t start = head < 0 ? index : (size_t)head;
        char *header = join_codes(state, start, index);

        if (!header) {
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        unsigned char kind =
            scope ? MANO_BLANK_KIND_STATEMENT : block_kind(header);

        bool function =
            kind == MANO_BLANK_KIND_STATEMENT || strchr(header, '(') != NULL;

        free(header);

        if (push_byte_p(&cursor->frames, &cursor->frame_count,
                        &cursor->frame_capacity, kind) != MANO_OK) {
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        // The open-line and function stacks are parallel, so they grow and
        // append together.
        if (grow_pair((void **)&cursor->body_lines,
                      (void **)&cursor->body_functions, cursor->body_count,
                      &cursor->body_capacity, sizeof(size_t),
                      sizeof(bool)) != MANO_OK) {
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        cursor->body_lines[cursor->body_count] = index;
        cursor->body_functions[cursor->body_count] = function;
        cursor->body_count++;

        cursor->blocks->opens[index] = kind;

        if (push_diff_p(&cursor->pending, &cursor->pending_count,
                        &cursor->pending_capacity, -1) != MANO_OK) {
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        if (push_size_p(&cursor->closed_at, &cursor->closed_count,
                        &cursor->closed_capacity, (size_t)-1) != MANO_OK) {
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        return MANO_OK;
    }

    char delim = is_list_brace(state, index, position, cursor) ? 'L' : 'E';
    push_delim(cursor, delim, index);
    open_statement(cursor, index);
    return MANO_OK;
}

static void scan_closer(char closer, size_t index, const char *rest,
                        c_cursor_t *cursor) {
    if (cursor->delim_count == 0U) {
        return;
    }

    char top = cursor->delims[cursor->delim_count - 1U];

    if (closer == '}') {
        if (top == 'E' || top == 'L') {
            pop_delim(cursor, index);
            return;
        }

        if (top != '{') {
            return;
        }
    } else {
        char expected = closer == ')' ? '(' : '[';

        if (top != expected) {
            return;
        }
    }

    pop_delim(cursor, index);

    if (closer != '}') {
        return;
    }

    close_statement(cursor, cursor->pending_count - 1U, index, false);

    cursor->pending_count--;
    cursor->closed_count--;

    unsigned char kind = MANO_BLANK_KIND_DEFINITION;
    size_t opened_line = index;
    bool opened_function = false;

    if (cursor->frame_count > 0U) {
        kind = cursor->frames[--cursor->frame_count];
    }

    if (cursor->body_count > 0U) {
        opened_line = cursor->body_lines[--cursor->body_count];
        opened_function = cursor->body_functions[cursor->body_count];
    }

    mano_blank_pair_t pair;
    pair.open = opened_line;
    pair.close = index;
    pair.function = opened_function;

    push_pair_p(&cursor->blocks->pairs, &cursor->blocks->pair_count,
                &cursor->blocks->pair_capacity, pair);

    if (cursor->blocks->closes[index] == MANO_BLANK_KIND_NONE) {
        cursor->blocks->closes[index] = kind;
    }

    while (isspace((unsigned char)*rest)) {
        rest++;
    }

    if (strncmp(rest, "else", 4U) == 0 || strncmp(rest, "while", 5U) == 0) {
        return;
    }

    size_t depth = body_tail_depth(cursor);

    for (size_t entry = depth; entry < cursor->delim_count; entry++) {
        if (cursor->delims[entry] != '{') {
            return;
        }
    }

    close_statement(cursor, cursor->pending_count - 1U, index, true);
}

static void scan_separator(c_cursor_t *cursor, size_t index) {
    if (cursor->delim_count > 0U &&
        cursor->delims[cursor->delim_count - 1U] != '{') {
        return;
    }

    close_statement(cursor, cursor->pending_count - 1U, index, false);
}

static void scan_code_line(const mano_blank_state_t *state, const char *code,
                           size_t index, c_cursor_t *cursor) {
    size_t size = strlen(code);

    for (size_t position = 0; position < size; position++) {
        char ch = code[position];

        if (ch == '(' || ch == '[' || ch == '{') {
            scan_opener(state, ch, index, position, cursor);
        } else if (ch == ')' || ch == ']' || ch == '}') {
            scan_closer(ch, index, code + position + 1U, cursor);
        } else if (ch == ';') {
            scan_separator(cursor, index);
        } else if (!isspace((unsigned char)ch)) {
            open_statement(cursor, index);
        }
    }

    if (is_label(code)) {
        close_statement(cursor, cursor->pending_count - 1U, index, false);
    }

    if (line_continues(cursor, code)) {
        cursor->blocks->continuations[index] = true;
    }

    if (cursor->delim_count > 0U &&
        cursor->delims[cursor->delim_count - 1U] != '{') {
        cursor->blocks->expr_edges[index] = true;
    }
}

static void scan_preprocessor(const char *code, size_t index,
                              c_cursor_t *cursor) {
    cursor->pending[cursor->pending_count - 1U] = -1;

    if (preprocessor_name_in(code, MANO_PREPROCESSOR_OPENERS, 3U)) {
        push_size_p(&cursor->regions, &cursor->region_count,
                    &cursor->region_capacity, index);
    } else if (preprocessor_name_is(code, MANO_PREPROCESSOR_CLOSER) &&
               cursor->region_count > 0U) {
        size_t start = cursor->regions[--cursor->region_count];
        (void)span_append(cursor, start, index);
    }
}

static int compare_pair_open_desc(const void *left, const void *right) {
    const mano_blank_pair_t *first = left;
    const mano_blank_pair_t *second = right;

    if (first->open != second->open) {
        return first->open > second->open ? -1 : 1;
    }

    return 0;
}

static void mark_tight_bodies(const mano_blank_state_t *state,
                              mano_blank_blocks_t *blocks,
                              const mano_blank_range_t *spans,
                              size_t span_count) {
    static const size_t MANO_NO_OWNER = (size_t)-2;

    size_t *owner = malloc(state->line_count * sizeof(size_t));
    bool *single = calloc(state->line_count, sizeof(bool));

    if (!owner || !single) {
        free(owner);
        free(single);
        return;
    }

    for (size_t index = 0; index < state->line_count; index++) {
        owner[index] = MANO_NO_OWNER;
    }

    mano_blank_pair_t *sorted =
        malloc(blocks->pair_count * sizeof(mano_blank_pair_t));

    if (!sorted) {
        free(owner);
        free(single);
        return;
    }

    memcpy(sorted, blocks->pairs,
           blocks->pair_count * sizeof(mano_blank_pair_t));

    qsort(sorted, blocks->pair_count, sizeof(mano_blank_pair_t),
          compare_pair_open_desc);

    for (size_t entry = 0; entry < blocks->pair_count; entry++) {
        for (size_t line = sorted[entry].open + 1U; line < sorted[entry].close;
             line++) {
            if (owner[line] == MANO_NO_OWNER) {
                owner[line] = sorted[entry].open;
            }
        }
    }

    for (size_t entry = 0; entry < span_count; entry++) {
        if (spans[entry].first == spans[entry].last) {
            single[spans[entry].first] = true;
        }
    }

    for (size_t entry = 0; entry < blocks->pair_count; entry++) {
        mano_blank_pair_t pair = blocks->pairs[entry];

        if (!pair.function) {
            continue;
        }

        size_t body_count = 0;
        bool all_single = true;

        for (size_t line = pair.open + 1U; line < pair.close; line++) {
            if (owner[line] == pair.open &&
                code_line_nonempty(state->codes[line])) {
                body_count++;

                if (!single[line]) {
                    all_single = false;
                }
            }
        }

        if (body_count >= 2U && body_count <= 3U && all_single) {
            mano_blank_range_t span;
            span.first = pair.open;
            span.last = pair.close;

            push_range_p(&blocks->tight, &blocks->tight_count,
                         &blocks->tight_capacity, span);
        }
    }

    free(sorted);
    free(owner);
    free(single);
}

static mano_status_t scan_c_units(const mano_blank_state_t *state,
                                  mano_blank_unit_t **units, size_t *unit_count,
                                  mano_blank_blocks_t *blocks) {
    blocks->opens = calloc(state->line_count, sizeof(unsigned char));
    blocks->closes = calloc(state->line_count, sizeof(unsigned char));
    blocks->continuations = calloc(state->line_count, sizeof(bool));
    blocks->wraps = calloc(state->line_count, sizeof(bool));
    blocks->expr_edges = calloc(state->line_count, sizeof(bool));
    *units = NULL;
    *unit_count = 0;

    if (!blocks->opens || !blocks->closes || !blocks->continuations ||
        !blocks->wraps || !blocks->expr_edges) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    c_cursor_t cursor;
    memset(&cursor, 0, sizeof(cursor));
    cursor.blocks = blocks;

    mano_status_t status = push_diff_p(&cursor.pending, &cursor.pending_count,
                                       &cursor.pending_capacity, -1);

    if (status == MANO_OK) {
        status = push_size_p(&cursor.closed_at, &cursor.closed_count,
                             &cursor.closed_capacity, (size_t)-1);
    }

    if (status == MANO_OK) {
        for (size_t index = 0; index < state->line_count; index++) {
            const char *code = state->codes[index];

            if (!code_line_nonempty(code)) {
                continue;
            }

            if (is_preprocessor(code)) {
                scan_preprocessor(code, index, &cursor);
            } else {
                scan_code_line(state, code, index, &cursor);
            }
        }

        for (size_t entry = 0; entry < cursor.region_count; entry++) {
            status = span_append(&cursor, cursor.regions[entry],
                                 state->line_count - 1U);
        }
    }

    if (status == MANO_OK) {
        *units = malloc(cursor.span_count * sizeof(mano_blank_unit_t));

        if (!*units) {
            status = MANO_ERROR_OUT_OF_MEMORY;
        } else {
            for (size_t entry = 0; entry < cursor.span_count; entry++) {
                (*units)[entry] =
                    mano_blank_build_unit(state, cursor.spans[entry].first,
                                          cursor.spans[entry].last, -1);
            }

            *unit_count = cursor.span_count;
        }
    }

    mark_tight_bodies(state, blocks, cursor.spans, cursor.span_count);

    free(cursor.delims);
    free(cursor.delim_lines);
    free(cursor.pending);
    free(cursor.closed_at);
    free(cursor.regions);
    free(cursor.spans);
    free(cursor.frames);
    free(cursor.body_lines);
    free(cursor.body_functions);
    return status;
}

// ---- flat record bodies ----

static size_t flat_code_lines(const mano_blank_state_t *state, size_t first,
                              size_t last) {
    size_t count = 0;

    for (size_t line = first; line <= last; line++) {
        if (!code_line_nonempty(state->codes[line])) {
            continue;
        }

        const char *code = state->codes[line];

        while (isspace((unsigned char)*code)) {
            code++;
        }

        size_t end = strlen(code);

        while (end > 0U && isspace((unsigned char)code[end - 1U])) {
            end--;
        }

        while (end > 0U && strchr("{};,", code[0]) != NULL) {
            code++;
            end--;
        }

        while (end > 0U && strchr("{};,", code[end - 1U]) != NULL) {
            end--;
        }

        if (end > 0U) {
            count++;
        }
    }

    return count;
}

static bool simple_body(const mano_blank_state_t *state,
                        const mano_blank_unit_t *units, size_t unit_count,
                        const bool *inserts, size_t start, size_t end) {
    (void)state;

    for (size_t entry = 0; entry < unit_count; entry++) {
        bool multiline =
            units[entry].end > units[entry].start || units[entry].doc;

        if (!multiline ||
            (units[entry].start <= start && end <= units[entry].end)) {
            continue;
        }

        if (start <= units[entry].start && units[entry].end <= end) {
            return false;
        }
    }

    for (size_t index = start + 1U; index <= end; index++) {
        if (inserts[index]) {
            return false;
        }
    }

    return true;
}

static mano_status_t
c_flat_bodies(const mano_blank_state_t *state, const mano_blank_unit_t *units,
              size_t unit_count, const mano_blank_blocks_t *blocks,
              const bool *inserts, mano_blank_range_t **out_flat,
              size_t *out_flat_count) {
    *out_flat = NULL;
    *out_flat_count = 0;
    mano_blank_range_t *flat = NULL;
    size_t flat_count = 0;
    size_t flat_capacity = 0;
    mano_status_t status = MANO_OK;

    for (size_t entry = 0; entry < blocks->pair_count && status == MANO_OK;
         entry++) {
        size_t open_line = blocks->pairs[entry].open;
        size_t close_line = blocks->pairs[entry].close;

        if (blocks->opens[open_line] != MANO_BLANK_KIND_DEFINITION) {
            continue;
        }

        size_t head = (size_t)-1;

        for (size_t unit = 0; unit < unit_count; unit++) {
            if (units[unit].end == close_line &&
                units[unit].start <= open_line &&
                (head == (size_t)-1 || units[unit].start < head)) {
                head = units[unit].start;
            }
        }

        if (head == (size_t)-1) {
            continue;
        }

        bool has_record = false;
        bool has_enum = false;

        for (size_t line = head; line <= open_line && status == MANO_OK;
             line++) {
            const char *code = state->codes[line];

            while (*code != '\0') {
                if (!isalnum((unsigned char)*code) && *code != '_' &&
                    *code != '$') {
                    code++;
                    continue;
                }

                size_t size = 0;

                while (isalnum((unsigned char)code[size]) ||
                       code[size] == '_' || code[size] == '$') {
                    size++;
                }

                if ((size == 6U && memcmp(code, "struct", 6U) == 0) ||
                    (size == 5U && memcmp(code, "union", 5U) == 0)) {
                    has_record = true;
                } else if (size == 4U && memcmp(code, "enum", 4U) == 0) {
                    has_enum = true;
                }

                code += size;
            }
        }

        if (!has_record || has_enum) {
            continue;
        }

        if (flat_code_lines(state, open_line + 1U, close_line - 1U) <= 3U &&
            simple_body(state, units, unit_count, inserts, open_line,
                        close_line)) {
            mano_blank_range_t span;
            span.first = open_line;
            span.last = close_line;
            status = push_range_p(&flat, &flat_count, &flat_capacity, span);
        }
    }

    if (status != MANO_OK) {
        free(flat);
        return status;
    }

    *out_flat = flat;
    *out_flat_count = flat_count;
    return MANO_OK;
}

// ---- entry ----

static mano_status_t read_c(const char *text, mano_blank_state_t *state) {
    mano_status_t status =
        mano_text_split_lines(text, &state->lines, &state->line_count);

    if (status != MANO_OK) {
        return status;
    }

    size_t count = state->line_count;
    state->codes = calloc(count, sizeof(char *));
    state->zone = calloc(count, sizeof(bool));
    state->frozen = calloc(count, sizeof(bool));
    state->open_ends = calloc(count, sizeof(bool));
    state->literal = calloc(count, sizeof(bool));
    bool *comment_frozen = calloc(count, sizeof(bool));
    bool *directive_frozen = calloc(count, sizeof(bool));
    bool *directive_open = calloc(count, sizeof(bool));
    state->doc_prefixes = MANO_DOC_PREFIXES;
    state->doc_prefix_count = 3U;

    if (!state->codes || !state->zone || !state->frozen || !state->open_ends ||
        !state->literal || !comment_frozen || !directive_frozen ||
        !directive_open) {
        free(comment_frozen);
        free(directive_frozen);
        free(directive_open);
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    status = mask_code_lines(state->lines, count, state->codes, state->frozen,
                             state->open_ends);

    if (status == MANO_OK) {
        mano_blank_format_off_zones(state->lines, count, state->zone);

        mano_blank_frozen_directives(state->codes, count, directive_frozen,
                                     directive_open);

        for (size_t index = 0; index < count; index++) {
            if (directive_frozen[index]) {
                state->frozen[index] = true;
            }

            if (directive_open[index]) {
                state->open_ends[index] = true;
            }
        }
    }

    free(comment_frozen);
    free(directive_frozen);
    free(directive_open);
    return status;
}

mano_blank_rules_t mano_blank_rules_c(void) {
    mano_blank_rules_t rules;
    memset(&rules, 0, sizeof(rules));
    rules.read = read_c;
    rules.units = scan_c_units;
    rules.top = c_top;
    rules.tail = c_tail;
    rules.open_edge = c_open_edge;
    rules.close_edge = c_close_edge;
    rules.list_gap = c_list_gap;
    rules.row_gap = c_row_gap;
    rules.flat_bodies = c_flat_bodies;
    return rules;
}
