#include "manotete/tools/embed/locales.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/tools/embed/common.h"
#include "manotete/tools/embed/json.h"

// Order and shape of the generated files must stay byte-identical to the
// retired Python embedder: same guards, same declarations, same 16-byte hex
// rows. The JSON reader rejects duplicate keys, non-objects, empty tables,
// non-camelCase keys, empty texts and languages whose key sets diverge.

#define MANO_EMBED_LOCALES_MIN_ARGUMENTS 6

typedef struct mano_embed_language {
    const char *code;
    char *code_owned;
    mano_embed_json_document_t document;
} mano_embed_language_t;

static const char *file_name_of(const char *path) {
    const char *name = strrchr(path, '/');

    if (name == NULL) {
        name = strrchr(path, '\\');
    }

    return name == NULL ? path : name + 1U;
}

static int camel_case_check(const char *key) {
    // ^[a-z][A-Za-z0-9]*$: a lowercase head and only alphanumerics after.
    if (key[0] == '\0' || !islower((unsigned char)key[0])) {
        return 0;
    }

    for (const char *cursor = key + 1U; *cursor != '\0'; ++cursor) {
        if (!isalnum((unsigned char)*cursor)) {
            return 0;
        }
    }

    return 1;
}

// Split on '-' and '_', lowercase the tokens, capitalize every token after
// the first and join them; empty tokens are dropped.
static int camel_case_build(mano_deflate_buffer_t *out, const char *value) {
    int token_start = 1;

    for (const char *cursor = value; *cursor != '\0'; ++cursor) {
        if (*cursor == '-' || *cursor == '_') {
            token_start = 1;
            continue;
        }

        const char mapped =
            (char)(token_start ? toupper((unsigned char)*cursor)
                               : tolower((unsigned char)*cursor));

        if (mano_deflate_buffer_append_byte(out, (uint8_t)mapped) !=
            MANO_DEFLATE_OK) {
            return 0;
        }

        token_start = 0;
    }

    return 1;
}

// Build "language<SelectorLabel>" for a language code, capitalized like the
// reference: "en" -> "languageEn", "pt-br" -> "languagePtBr". Returns NULL
// on OOM.
static char *selector_label_key(const char *code) {
    mano_deflate_buffer_t label;

    mano_deflate_buffer_init(&label);

    const int ok =
        mano_deflate_buffer_append_text(&label, "language") ==
            MANO_DEFLATE_OK &&
        camel_case_build(&label, code) &&
        mano_deflate_buffer_append_byte(&label, '\0') == MANO_DEFLATE_OK;

    if (!ok) {
        mano_deflate_buffer_free(&label);
        return NULL;
    }

    return (char *)label.data;
}

// Map a JSON parse status to the message the reference embedder prints.
static const char *json_message(mano_embed_json_status_t status) {
    switch (status) {
    case MANO_EMBED_JSON_IO:
        return "cannot be read";
    case MANO_EMBED_JSON_ALLOC:
        return "ran out of memory while parsing";
    case MANO_EMBED_JSON_PARSE:
        return "is not valid JSON";
    case MANO_EMBED_JSON_DUPLICATE:
        return "holds duplicate keys in its JSON object";
    default:
        return "is not valid JSON";
    }
}

// A value holding an interior NUL byte cannot live in the NUL-terminated
// arena, so it is refused the way the reference embedder refuses it.
static int holds_nul(const char *value, size_t size) {
    return memchr(value, '\0', size) != NULL;
}

static int append_entry_error(mano_deflate_buffer_t *errors, const char *name,
                              const char *key) {
    return mano_deflate_buffer_append_text(errors, name) == MANO_DEFLATE_OK &&
           mano_deflate_buffer_append_text(errors, " key \"") ==
               MANO_DEFLATE_OK &&
           mano_deflate_buffer_append_text(errors, key) == MANO_DEFLATE_OK;
}

static int load_language(const char *path, mano_embed_language_t *language,
                         mano_deflate_buffer_t *errors) {
    const char *name = file_name_of(path);

    mano_embed_json_document_t document;

    const mano_embed_json_status_t status =
        mano_embed_json_parse_file(path, &document);

    if (status != MANO_EMBED_JSON_OK) {
        (void)mano_deflate_buffer_append_text(errors, name);
        (void)mano_deflate_buffer_append_text(errors, " ");
        (void)mano_deflate_buffer_append_text(errors, json_message(status));
        (void)mano_deflate_buffer_append_byte(errors, '\n');

        return 0;
    }

    if (document.count < 1U) {
        (void)mano_deflate_buffer_append_text(errors, name);
        (void)mano_deflate_buffer_append_text(errors, " has no text entries\n");

        mano_embed_json_document_free(&document);
        return 0;
    }

    // Values may hold any byte except NUL; since the JSON reader interns
    // strings with a single terminator, the raw byte span between entries in
    // its buffer is what gets checked, not the strlen the NUL would cut
    // short. The reader itself refuses raw control characters, so any NUL a
    // source wrote as \u0000 arrives decoded and must be detected here.
    for (size_t index = 0U; index < document.count; ++index) {
        const mano_embed_json_entry_t *entry = &document.entries[index];

        if (!camel_case_check(entry->key)) {
            (void)mano_deflate_buffer_append_text(errors, name);

            (void)mano_deflate_buffer_append_text(errors,
                                                  " has non-camelCase key \"");

            (void)mano_deflate_buffer_append_text(errors, entry->key);
            (void)mano_deflate_buffer_append_text(errors, "\"\n");

            mano_embed_json_document_free(&document);
            return 0;
        }

        if (entry->value[0] == '\0') {
            if (!append_entry_error(errors, name, entry->key) ||
                mano_deflate_buffer_append_text(errors, "\" is empty\n") !=
                    MANO_DEFLATE_OK) {
                mano_embed_json_document_free(&document);
                return 0;
            }

            return 0;
        }

        // An escaped \u0000 decoded into the buffer would terminate the
        // value early; the reader reports the true value size.
        if (holds_nul(entry->value, entry->value_size)) {
            if (!append_entry_error(errors, name, entry->key) ||
                mano_deflate_buffer_append_text(
                    errors, "\" holds a NUL byte\n") != MANO_DEFLATE_OK) {
                mano_embed_json_document_free(&document);
                return 0;
            }

            return 0;
        }
    }

    language->code_owned = NULL;
    language->document = document;

    return 1;
}

static void free_languages(mano_embed_language_t *languages,
                           size_t language_count) {
    for (size_t index = 0U; index < language_count; ++index) {
        free(languages[index].code_owned);
        mano_embed_json_document_free(&languages[index].document);
    }

    free(languages);
}

int mano_embed_locales_main(int argc, char **argv) {
    if (argc < MANO_EMBED_LOCALES_MIN_ARGUMENTS) {
        fprintf(stderr, "usage: embed_locales <output.h> <output.c> <prefix> "
                        "<default-code> <source>...\n");

        return 1;
    }

    const char *header_path = argv[1];
    const char *source_path = argv[2];
    const char *prefix = argv[3];
    const char *default_language = argv[4];

    mano_embed_language_t *languages =
        calloc((size_t)(argc - 5), sizeof(*languages));

    if (languages == NULL) {
        fprintf(stderr, "locales error: out of memory\n");
        return 1;
    }

    size_t language_count = 0U;
    mano_deflate_buffer_t errors;

    mano_deflate_buffer_init(&errors);

    for (int index = 5; index < argc; ++index) {
        const char *name = file_name_of(argv[index]);

        // The language code is the file's stem: everything up to the last
        // dot of its name.
        const char *dot = strrchr(name, '.');

        const size_t code_size =
            dot == NULL ? strlen(name) : (size_t)(dot - name);

        char *code = malloc(code_size + 1U);

        if (code == NULL) {
            fprintf(stderr, "locales error: out of memory\n");
            free_languages(languages, language_count);
            mano_deflate_buffer_free(&errors);

            return 1;
        }

        memcpy(code, name, code_size);
        code[code_size] = '\0';

        if (!load_language(argv[index], &languages[language_count], &errors)) {
            free(code);
            free_languages(languages, language_count);

            fwrite(errors.data, 1U, errors.size, stderr);
            mano_deflate_buffer_free(&errors);

            return 1;
        }

        languages[language_count].code_owned = code;
        languages[language_count].code = code;
        language_count++;
    }

    mano_deflate_buffer_free(&errors);

    size_t default_index = language_count;

    for (size_t index = 0U; index < language_count; ++index) {
        if (strcmp(languages[index].code, default_language) == 0) {
            default_index = index;
            break;
        }
    }

    if (default_index == language_count) {
        fprintf(stderr,
                "locales: default language \"%s\" is not one of the language "
                "files\n",
                default_language);

        free_languages(languages, language_count);

        return 1;
    }

    // Key sets must match exactly, in order, starting from the first file.
    for (size_t index = 1U; index < language_count; ++index) {
        const mano_embed_json_document_t *first = &languages[0].document;
        const mano_embed_json_document_t *current = &languages[index].document;

        int same = current->count == first->count;

        for (size_t entry = 0U; same && entry < current->count; ++entry) {
            same = strcmp(current->entries[entry].key,
                          first->entries[entry].key) == 0;
        }

        if (!same) {
            fprintf(stderr,
                    "locales: %s does not define the same keys as the first "
                    "language file\n",
                    file_name_of(argv[5 + (int)index]));

            free_languages(languages, language_count);

            return 1;
        }
    }

    // Every language must carry its own selector label key.
    for (size_t index = 0U; index < language_count; ++index) {
        char *selector = selector_label_key(languages[index].code);

        if (selector == NULL) {
            fprintf(stderr, "locales error: out of memory\n");
            free_languages(languages, language_count);
            return 1;
        }

        int found = 0;

        for (size_t entry = 0U; entry < languages[index].document.count;
             ++entry) {
            if (strcmp(languages[index].document.entries[entry].key,
                       selector) == 0) {
                found = 1;
                break;
            }
        }

        if (!found) {
            fprintf(stderr,
                    "locales: %s is missing the selector label key \"%s\"\n",
                    file_name_of(argv[5 + (int)index]), selector);

            free(selector);
            free_languages(languages, language_count);

            return 1;
        }

        free(selector);
    }

    // The default language goes first and defines the key order.
    mano_embed_language_t ordered_first = languages[default_index];

    memmove(&languages[1], &languages[0], default_index * sizeof(*languages));

    languages[0] = ordered_first;

    // Build the raw arena: every language block holds the texts of the
    // shared keys in order, each terminated by one NUL byte.
    mano_deflate_buffer_t raw;

    mano_deflate_buffer_init(&raw);

    size_t *offsets = malloc(language_count * sizeof(*offsets));

    if (offsets == NULL) {
        fprintf(stderr, "locales error: out of memory\n");
        free_languages(languages, language_count);
        return 1;
    }

    for (size_t index = 0U; index < language_count; ++index) {
        offsets[index] = raw.size;
        const mano_embed_json_document_t *document = &languages[index].document;

        for (size_t entry = 0U; entry < document->count; ++entry) {
            const char *value = document->entries[entry].value;

            if (mano_deflate_buffer_append_text(&raw, value) !=
                    MANO_DEFLATE_OK ||
                mano_deflate_buffer_append_byte(&raw, '\0') !=
                    MANO_DEFLATE_OK) {
                fprintf(stderr, "locales error: out of memory\n");
                free(offsets);
                free_languages(languages, language_count);

                return 1;
            }
        }
    }

    const mano_embed_bytes_result_t blob =
        mano_embed_compress(raw.data, raw.size);

    if (blob.status != MANO_EMBED_OK) {
        fprintf(stderr, "locales error: compression failed\n");
        free(offsets);
        free(raw.data);
        free_languages(languages, language_count);

        return 1;
    }

    // Generate the header into memory first, so a failure never leaves a
    // half-written pair behind.
    mano_deflate_buffer_t header;

    mano_deflate_buffer_init(&header);

    int failed =
        mano_deflate_buffer_append_text(
            &header, "#ifndef MANO_LOCALES_EMBEDDED_H\n"
                     "#define MANO_LOCALES_EMBEDDED_H\n"
                     "\n"
                     "#include <stddef.h>\n"
                     "#include <stdint.h>\n"
                     "\n"
                     "/// One language block of the embedded locale table: its "
                     "NUL-terminated\n"
                     "/// code, the NUL-terminated catalog key of its selector "
                     "label and the\n"
                     "/// byte offset of its texts inside the inflated blob.\n"
                     "typedef struct mano_i18n_embedded_language_entry {\n"
                     "    const char *code;\n"
                     "    const char *name_key;\n"
                     "    uint32_t texts_offset;\n"
                     "} mano_i18n_embedded_language_entry_t;\n"
                     "\n"
                     "// The embedded locale data: every language's texts as "
                     "one raw DEFLATE\n") != MANO_DEFLATE_OK;

    if (!failed) {
        failed =
            mano_deflate_buffer_append_text(&header, "// blob. ") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&header, default_language) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(
                &header,
                " is the default language; its file defines\n"
                "// the key order and count. Each language block holds the "
                "texts of\n"
                "// the keys in that order, each terminated by one NUL byte.\n"
                "\n") != MANO_DEFLATE_OK;
    }

    for (size_t entry = 0U; !failed && entry < languages[0].document.count;
         ++entry) {
        failed = mano_deflate_buffer_append_text(
                     &header, "extern const char ") != MANO_DEFLATE_OK ||
                 mano_deflate_buffer_append_text(&header, prefix) !=
                     MANO_DEFLATE_OK ||
                 mano_deflate_buffer_append_text(&header, "_key_") !=
                     MANO_DEFLATE_OK ||
                 mano_deflate_buffer_append_text(
                     &header, languages[0].document.entries[entry].key) !=
                     MANO_DEFLATE_OK ||
                 mano_deflate_buffer_append_text(&header, "[];\n") !=
                     MANO_DEFLATE_OK;
    }

    if (!failed) {
        failed =
            mano_deflate_buffer_append_text(&header, "\n"
                                                     "extern const size_t ") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&header, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(
                &header, "_key_count;\n"
                         "extern const char *const ") != MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&header, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&header, "_keys[];\n"
                                                     "extern const size_t ") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&header, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&header, "_language_count;\n"
                                                     "extern const char ") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&header, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(
                &header, "_default_language[];\n"
                         "extern const unsigned char ") != MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&header, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(
                &header, "_blob[];\n"
                         "extern const uint32_t ") != MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&header, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(
                &header, "_blob_size;\n"
                         "extern const uint32_t ") != MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&header, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(
                &header, "_blob_raw_size;\n"
                         "extern const mano_i18n_embedded_language_entry_t ") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&header, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(
                &header,
                "_languages[];\n"
                "\n"
                "#endif // MANO_LOCALES_EMBEDDED_H\n") != MANO_DEFLATE_OK;
    }

    // Generate the source.
    mano_deflate_buffer_t source;

    mano_deflate_buffer_init(&source);

    if (!failed) {
        failed = mano_deflate_buffer_append_text(
                     &source, "#include \"locales_embedded.h\"\n"
                              "\n"
                              "#include <stddef.h>\n"
                              "#include <stdint.h>\n"
                              "\n") != MANO_DEFLATE_OK;
    }

    for (size_t entry = 0U; !failed && entry < languages[0].document.count;
         ++entry) {
        failed =
            mano_deflate_buffer_append_text(&source, "const char ") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, "_key_") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(
                &source, languages[0].document.entries[entry].key) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, "[] = ") !=
                MANO_DEFLATE_OK ||
            mano_embed_append_c_string(
                &source, languages[0].document.entries[entry].key) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, ";\n") != MANO_DEFLATE_OK;
    }

    char number[32];

#define MANO_EMBED_APPEND_NUMBER(buffer, value)                                \
    (snprintf(number, sizeof(number), "%llu", (unsigned long long)(value)) >=  \
         0 &&                                                                  \
     mano_deflate_buffer_append_text((buffer), number) == MANO_DEFLATE_OK)

    if (!failed) {
        failed =
            mano_deflate_buffer_append_text(&source, "\nconst size_t ") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, "_key_count = ") !=
                MANO_DEFLATE_OK ||
            !MANO_EMBED_APPEND_NUMBER(&source, languages[0].document.count) ||
            mano_deflate_buffer_append_text(
                &source, ";\n\nconst char *const ") != MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, "_keys[] = {\n") !=
                MANO_DEFLATE_OK;
    }

    for (size_t entry = 0U; !failed && entry < languages[0].document.count;
         ++entry) {
        failed =
            mano_deflate_buffer_append_text(&source, "    ") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, "_key_") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(
                &source, languages[0].document.entries[entry].key) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, ",\n") != MANO_DEFLATE_OK;
    }

    if (!failed) {
        failed = mano_deflate_buffer_append_text(
                     &source, "};\n\nconst char ") != MANO_DEFLATE_OK ||
                 mano_deflate_buffer_append_text(&source, prefix) !=
                     MANO_DEFLATE_OK ||
                 mano_deflate_buffer_append_text(
                     &source, "_default_language[] = ") != MANO_DEFLATE_OK ||
                 mano_embed_append_c_string(&source, default_language) !=
                     MANO_DEFLATE_OK ||
                 mano_deflate_buffer_append_text(
                     &source, ";\n\nconst unsigned char ") != MANO_DEFLATE_OK ||
                 mano_deflate_buffer_append_text(&source, prefix) !=
                     MANO_DEFLATE_OK ||
                 mano_deflate_buffer_append_text(&source, "_blob[] = {\n") !=
                     MANO_DEFLATE_OK;
    }

    if (!failed) {
        failed =
            mano_embed_append_byte_array(&source, blob.data, blob.size) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, "};\n\nconst uint32_t ") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(
                &source, "_blob_size = (uint32_t)sizeof(") != MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(
                &source, "_blob);\nconst uint32_t ") != MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, "_blob_raw_size = ") !=
                MANO_DEFLATE_OK ||
            !MANO_EMBED_APPEND_NUMBER(&source, raw.size) ||
            mano_deflate_buffer_append_text(&source, "u;\n\n") !=
                MANO_DEFLATE_OK;
    }

    if (!failed) {
        failed = mano_deflate_buffer_append_text(
                     &source, "const mano_i18n_embedded_language_entry_t ") !=
                     MANO_DEFLATE_OK ||
                 mano_deflate_buffer_append_text(&source, prefix) !=
                     MANO_DEFLATE_OK ||
                 mano_deflate_buffer_append_text(
                     &source, "_languages[] = {\n") != MANO_DEFLATE_OK;
    }

    for (size_t index = 0U; !failed && index < language_count; ++index) {
        char *selector = selector_label_key(languages[index].code);

        if (selector == NULL) {
            failed = 1;
            break;
        }

        failed =
            mano_deflate_buffer_append_text(&source, "    { ") !=
                MANO_DEFLATE_OK ||
            mano_embed_append_c_string(&source, languages[index].code) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, ", ") != MANO_DEFLATE_OK ||
            mano_embed_append_c_string(&source, selector) != MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, ", ") != MANO_DEFLATE_OK ||
            !MANO_EMBED_APPEND_NUMBER(&source, offsets[index]) ||
            mano_deflate_buffer_append_text(&source, "u },\n") !=
                MANO_DEFLATE_OK;

        free(selector);
    }

    if (!failed) {
        failed =
            mano_deflate_buffer_append_text(&source, "};\n\nconst size_t ") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source,
                                            "_language_count =\n"
                                            "    sizeof(") != MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, "_languages) / sizeof(") !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, prefix) !=
                MANO_DEFLATE_OK ||
            mano_deflate_buffer_append_text(&source, "_languages[0]);\n") !=
                MANO_DEFLATE_OK;
    }

#undef MANO_EMBED_APPEND_NUMBER

    if (failed) {
        fprintf(stderr, "locales error: out of memory\n");
        free(offsets);
        free(blob.data);
        mano_deflate_buffer_free(&raw);
        mano_deflate_buffer_free(&header);
        mano_deflate_buffer_free(&source);
        free_languages(languages, language_count);

        return 1;
    }

    const mano_embed_status_t header_written = mano_embed_write_if_changed(
        header_path, (const char *)header.data, header.size);

    const mano_embed_status_t source_written = mano_embed_write_if_changed(
        source_path, (const char *)source.data, source.size);

    printf("embedded %llu languages x %llu keys: %llu -> %llu bytes\n",
           (unsigned long long)language_count,
           (unsigned long long)languages[0].document.count,
           (unsigned long long)raw.size, (unsigned long long)blob.size);

    free(offsets);
    free(blob.data);
    mano_deflate_buffer_free(&raw);
    mano_deflate_buffer_free(&header);
    mano_deflate_buffer_free(&source);
    free_languages(languages, language_count);

    return header_written == MANO_EMBED_OK && source_written == MANO_EMBED_OK
               ? 0
               : 1;
}
