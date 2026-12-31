#include "manotete/tools/format/blank_cmake.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/tools/format/blank.h"
#include "manotete/tools/format/text.h"

static const char *const MANO_STATEMENT_OPENERS[] = {"if", "foreach", "while"};

static const char *const MANO_DEFINITION_OPENERS[] = {"function", "macro"};

static const char *const MANO_STATEMENT_CLOSERS[] = {"endif", "endforeach",
                                                     "endwhile"};

static const char *const MANO_DEFINITION_CLOSERS[] = {"endfunction",
                                                      "endmacro"};

static const char *const MANO_STATEMENT_BRANCHES[] = {"elseif", "else"};

#define MANO_OPENER_COUNT 5U
#define MANO_CLOSER_COUNT 5U
#define MANO_BRANCH_COUNT 2U

typedef enum cmake_mask_state_t {
    CMAKE_CODE,
    CMAKE_QUOTED,
    CMAKE_BRACKET
} cmake_mask_state_t;

typedef struct cmake_scope_t {
    unsigned char kind;
    size_t start;
    size_t *heads;
    size_t head_count;
    size_t head_capacity;
    size_t *branches;
    size_t branch_count;
    size_t branch_capacity;
} cmake_scope_t;

typedef struct cmake_cursor_t {
    cmake_scope_t *stack;
    size_t stack_count;
    size_t stack_capacity;

    mano_blank_range_t
        *spans; // (start, end) with definition folded into a parallel flag list

    bool *definitions;
    size_t span_count;
    size_t span_capacity;
    mano_blank_blocks_t *blocks;
} cmake_cursor_t;

static bool command_in(const char *code, const char *const *words,
                       size_t count) {
    return mano_blank_identifier_in(code, words, count);
}

static bool command_in_all(const char *code) {
    return command_in(code, MANO_STATEMENT_OPENERS, 3U) ||
           command_in(code, MANO_DEFINITION_OPENERS, 2U) ||
           command_in(code, MANO_STATEMENT_CLOSERS, 3U) ||
           command_in(code, MANO_DEFINITION_CLOSERS, 2U) ||
           command_in(code, MANO_STATEMENT_BRANCHES, 2U);
}

static unsigned char cmake_kind(const char *code) {
    if (command_in(code, MANO_DEFINITION_OPENERS, 2U)) {
        return MANO_BLANK_KIND_DEFINITION;
    }

    return MANO_BLANK_KIND_STATEMENT;
}

static mano_status_t push_size(size_t **items, size_t *count, size_t *capacity,
                               size_t value) {
    if (*count == *capacity) {
        size_t grown = *capacity ? *capacity * 2U : 8U;
        size_t *moved = realloc(*items, grown * sizeof(size_t));

        if (!moved) {
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        *items = moved;
        *capacity = grown;
    }

    (*items)[(*count)++] = value;
    return MANO_OK;
}

static mano_status_t push_scope(cmake_cursor_t *cursor, unsigned char kind,
                                size_t start) {
    if (cursor->stack_count == cursor->stack_capacity) {
        size_t grown =
            cursor->stack_capacity ? cursor->stack_capacity * 2U : 8U;

        cmake_scope_t *moved =
            realloc(cursor->stack, grown * sizeof(cmake_scope_t));

        if (!moved) {
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        cursor->stack = moved;
        cursor->stack_capacity = grown;
    }

    cmake_scope_t *scope = &cursor->stack[cursor->stack_count++];
    scope->kind = kind;
    scope->start = start;
    scope->heads = NULL;
    scope->head_count = 0;
    scope->head_capacity = 0;
    scope->branches = NULL;
    scope->branch_count = 0;
    scope->branch_capacity = 0;
    return MANO_OK;
}

static mano_status_t ensure_span_capacity(cmake_cursor_t *cursor) {
    if (cursor->span_count < cursor->span_capacity) {
        return MANO_OK;
    }

    size_t grown = cursor->span_capacity ? cursor->span_capacity * 2U : 8U;

    mano_blank_range_t *moved_spans =
        realloc(cursor->spans, grown * sizeof(mano_blank_range_t));

    bool *moved_flags = realloc(cursor->definitions, grown * sizeof(bool));

    if (!moved_spans || !moved_flags) {
        free(moved_spans);
        free(moved_flags);
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    cursor->spans = moved_spans;
    cursor->definitions = moved_flags;
    cursor->span_capacity = grown;
    return MANO_OK;
}

static mano_status_t close_cmake_block(cmake_scope_t *scope, size_t index,
                                       cmake_cursor_t *cursor) {
    mano_status_t status = ensure_span_capacity(cursor);

    if (status != MANO_OK) {
        return status;
    }

    cursor->spans[cursor->span_count].first = scope->start;
    cursor->spans[cursor->span_count].last = index;

    cursor->definitions[cursor->span_count] =
        scope->kind == MANO_BLANK_KIND_DEFINITION;

    cursor->span_count++;

    cursor->blocks->closes[index] = scope->kind;

    for (size_t entry = 0; entry < scope->head_count; entry++) {
        cursor->blocks->opens[scope->heads[entry]] = scope->kind;
    }

    for (size_t entry = 0; entry < scope->branch_count; entry++) {
        cursor->blocks->closes[scope->branches[entry]] = scope->kind;
    }

    free(scope->heads);
    free(scope->branches);
    return MANO_OK;
}

static int cmake_enter_construct(const char *line, size_t index,
                                 mano_blank_line_buffer_t *buffer,
                                 size_t *new_index, char *closer,
                                 size_t closer_capacity) {
    size_t size = strlen(line);
    const char *tail = line + index;

    if (*tail == '#') {
        mano_blank_buffer_push_spaces(buffer, size - index);
        *new_index = size;
        closer[0] = '\0';
        return CMAKE_CODE;
    }

    if (*tail == '"') {
        mano_blank_buffer_push_spaces(buffer, 1U);
        *new_index = index + 1U;
        closer[0] = '\0';
        return CMAKE_QUOTED;
    }

    if (*tail == '[') {
        // [=*[
        size_t equals = 1U;

        while (tail[equals] == '=') {
            equals++;
        }

        if (tail[equals] == '[') {
            mano_blank_buffer_push_spaces(buffer, equals + 1U);
            *new_index = index + equals + 1U;

            size_t closer_size = equals + 2U;

            if (closer_size + 1U <= closer_capacity) {
                closer[0] = ']';
                memset(closer + 1, '=', equals);
                closer[equals + 1U] = ']';
                closer[closer_size] = '\0';
            } else {
                closer[0] = '\0';
            }

            return CMAKE_BRACKET;
        }
    }

    mano_blank_buffer_push(buffer, line[index]);
    *new_index = index + 1U;
    closer[0] = '\0';
    return CMAKE_CODE;
}

static mano_status_t mask_cmake_lines(char **lines, size_t count, char **codes,
                                      bool *frozen, bool *open_ends,
                                      bool *literal) {
    int state = CMAKE_CODE;
    mano_status_t status = MANO_OK;
    mano_blank_line_buffer_t buffer;
    memset(&buffer, 0, sizeof(buffer));
    char closer[64];

    for (size_t index = 0; index < count; index++) {
        const char *line = lines[index];
        size_t size = strlen(line);
        bool interior = state != CMAKE_CODE;
        int started_in = state;
        buffer.size = 0;

        if (buffer.data != NULL) {
            buffer.data[0] = '\0';
        }

        size_t position = 0;

        while (position < size && status == MANO_OK) {
            if (state == CMAKE_CODE) {
                state = cmake_enter_construct(
                    line, position, &buffer, &position, closer, sizeof(closer));

                continue;
            }

            bool closed = false;

            if (state == CMAKE_QUOTED) {
                position = mano_blank_mask_quoted(&buffer, line, position, '"',
                                                  &closed);
            } else {
                position = mano_blank_mask_until(&buffer, line, position,
                                                 closer, &closed);
            }

            if (closed) {
                state = CMAKE_CODE;
            }
        }

        if (state != CMAKE_CODE) {
            open_ends[index] = true;
        }

        if (interior) {
            frozen[index] = true;

            if (started_in == CMAKE_QUOTED || started_in == CMAKE_BRACKET) {
                literal[index] = true;
            }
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

static mano_status_t scan_cmake_units(const mano_blank_state_t *state,
                                      mano_blank_unit_t **units,
                                      size_t *unit_count,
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

    cmake_cursor_t cursor;
    memset(&cursor, 0, sizeof(cursor));
    cursor.blocks = blocks;
    mano_status_t status = MANO_OK;

    size_t depth = 0;
    size_t opened = (size_t)-1;
    char opener[64];
    opener[0] = '\0';

    for (size_t index = 0; index < state->line_count && status == MANO_OK;
         index++) {
        const char *code = state->codes[index];

        if (!code[strspn(code, " \t\r\v\f")]) {
            continue;
        }

        char name[64];
        name[0] = '\0';

        if (depth == 0U) {
            const char *word = NULL;
            size_t word_size = mano_blank_identifier(code, &word);

            if (word_size >= sizeof(name)) {
                word_size = sizeof(name) - 1U;
            }

            if (word_size > 0U) {
                memcpy(name, word, word_size);
                name[word_size] = '\0';
            }
        }

        if (cursor.stack_count > 0U) {
            bool is_closer = command_in(name, MANO_STATEMENT_CLOSERS, 3U) ||
                             command_in(name, MANO_DEFINITION_CLOSERS, 2U);

            if (is_closer) {
                cmake_scope_t scope = cursor.stack[--cursor.stack_count];
                status = close_cmake_block(&scope, index, &cursor);
            }
        }

        if (status == MANO_OK && name[0] != '\0') {
            bool is_opener = command_in(name, MANO_STATEMENT_OPENERS, 3U) ||
                             command_in(name, MANO_DEFINITION_OPENERS, 2U);

            if (is_opener) {
                status = push_scope(&cursor, cmake_kind(name), index);
            }
        }

        for (size_t position = 0; position < strlen(code) && status == MANO_OK;
             position++) {
            char ch = code[position];

            if (ch == '(') {
                if (depth == 0U) {
                    opened = index;
                    strcpy(opener, name);
                }

                depth++;
                continue;
            }

            if (ch != ')' || depth == 0U) {
                continue;
            }

            depth--;

            if (depth > 0U || opened == (size_t)-1) {
                continue;
            }

            bool block_command = command_in_all(opener);

            if (cursor.stack_count > 0U && block_command) {
                cmake_scope_t *scope = &cursor.stack[cursor.stack_count - 1U];

                if (push_size(&scope->heads, &scope->head_count,
                              &scope->head_capacity, index) != MANO_OK) {
                    status = MANO_ERROR_OUT_OF_MEMORY;
                    break;
                }

                if (command_in(opener, MANO_STATEMENT_BRANCHES, 2U) &&
                    push_size(&scope->branches, &scope->branch_count,
                              &scope->branch_capacity, index) != MANO_OK) {
                    status = MANO_ERROR_OUT_OF_MEMORY;
                    break;
                }
            } else if (!block_command) {
                if ((status = ensure_span_capacity(&cursor)) != MANO_OK) {
                    break;
                }

                cursor.spans[cursor.span_count].first = opened;
                cursor.spans[cursor.span_count].last = index;
                cursor.definitions[cursor.span_count] = false;
                cursor.span_count++;
            }

            opened = (size_t)-1;
            opener[0] = '\0';
        }
    }

    if (status == MANO_OK) {
        *units = malloc(cursor.span_count * sizeof(mano_blank_unit_t));

        if (!*units) {
            status = MANO_ERROR_OUT_OF_MEMORY;
        } else {
            for (size_t entry = 0; entry < cursor.span_count; entry++) {
                (*units)[entry] = mano_blank_build_unit(
                    state, cursor.spans[entry].first, cursor.spans[entry].last,
                    cursor.definitions[entry] ? 1 : 0);
            }

            *unit_count = cursor.span_count;
        }
    }

    for (size_t entry = 0; entry < cursor.stack_count; entry++) {
        free(cursor.stack[entry].heads);
        free(cursor.stack[entry].branches);
    }

    free(cursor.stack);
    free(cursor.spans);
    free(cursor.definitions);
    return status;
}

static mano_status_t read_cmake(const char *text, mano_blank_state_t *state) {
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

    if (!state->codes || !state->zone || !state->frozen || !state->open_ends ||
        !state->literal) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    return mask_cmake_lines(state->lines, count, state->codes, state->frozen,
                            state->open_ends, state->literal);
}

mano_blank_rules_t mano_blank_rules_cmake(void) {
    mano_blank_rules_t rules;
    memset(&rules, 0, sizeof(rules));
    rules.read = read_cmake;
    rules.units = scan_cmake_units;
    rules.top = mano_blank_block_top;
    rules.tail = mano_blank_block_tail;
    rules.open_edge = mano_blank_block_open_edge;
    rules.close_edge = mano_blank_block_close_edge;
    return rules;
}
