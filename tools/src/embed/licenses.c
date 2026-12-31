#include "manotete/tools/embed/licenses.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/tools/embed/common.h"

#define MANO_EMBED_LICENSES_MIN_ARGUMENTS 4

static const char *file_name_of(const char *path) {
    const char *name = strrchr(path, '/');

    if (name == NULL) {
        name = strrchr(path, '\\');
    }

    return name == NULL ? path : name + 1U;
}

// CRLF line endings fold to LF so the blob is identical on every platform.
static mano_embed_bytes_result_t read_normalized(const char *path) {
    const mano_embed_bytes_result_t raw = mano_embed_read_file(path);

    if (raw.status != MANO_EMBED_OK) {
        return raw;
    }

    size_t crlf = 0U;

    for (size_t index = 0U; index + 1U < raw.size; ++index) {
        if (raw.data[index] == '\r' && raw.data[index + 1U] == '\n') {
            ++crlf;
        }
    }

    if (crlf == 0U) {
        return raw;
    }

    uint8_t *folded = malloc(raw.size - crlf);

    if (folded == NULL) {
        free(raw.data);
        return (mano_embed_bytes_result_t){MANO_EMBED_ALLOC, NULL, 0U};
    }

    size_t cursor = 0U;

    for (size_t index = 0U; index < raw.size; ++index) {
        if (raw.data[index] == '\r' && index + 1U < raw.size &&
            raw.data[index + 1U] == '\n') {
            continue;
        }

        folded[cursor++] = raw.data[index];
    }

    free(raw.data);

    return (mano_embed_bytes_result_t){MANO_EMBED_OK, folded, raw.size - crlf};
}

int mano_embed_licenses_main(int argc, char **argv) {
    if (argc < MANO_EMBED_LICENSES_MIN_ARGUMENTS + 1) {
        fprintf(stderr,
                "usage: embed_licenses <output.h> <output.c> <source>...\n");

        return 1;
    }

    const char *header_path = argv[1];
    const char *source_path = argv[2];

    const size_t document_count = (size_t)(argc - 3);

    typedef struct mano_embed_document {
        const char *name;
        uint8_t *data;
        size_t size;
    } mano_embed_document_t;

    mano_embed_document_t *documents =
        calloc(document_count, sizeof(*documents));

    if (documents == NULL) {
        fprintf(stderr, "licenses error: out of memory\n");
        return 1;
    }

    int failed = 0;

    for (size_t index = 0U; index < document_count; ++index) {
        documents[index].name = file_name_of(argv[3 + (int)index]);

        const mano_embed_bytes_result_t payload =
            read_normalized(argv[3 + (int)index]);

        if (payload.status != MANO_EMBED_OK) {
            fprintf(stderr, "licenses error: %s cannot be read\n",
                    documents[index].name);

            failed = 1;
            break;
        }

        documents[index].data = payload.data;
        documents[index].size = payload.size;
    }

    if (!failed) {
        size_t raw_size = 0U;

        for (size_t index = 0U; index < document_count; ++index) {
            raw_size += documents[index].size;
        }

        uint8_t *raw = malloc(raw_size == 0U ? 1U : raw_size);

        if (raw == NULL) {
            fprintf(stderr, "licenses error: out of memory\n");
            failed = 1;
        } else {
            size_t cursor = 0U;

            for (size_t index = 0U; index < document_count; ++index) {
                memcpy(raw + cursor, documents[index].data,
                       documents[index].size);

                cursor += documents[index].size;
            }

            const mano_embed_bytes_result_t blob =
                mano_embed_compress(raw, raw_size);

            if (blob.status != MANO_EMBED_OK) {
                fprintf(stderr, "licenses error: compression failed\n");
                failed = 1;
            } else {
                // Build the header first so a failure never leaves a
                // half-written pair behind.
                static const char MANO_EMBED_LICENSES_HEADER[] =
                    "#ifndef MANO_GAME_ABOUT_LICENSES_EMBEDDED_H\n"
                    "#define MANO_GAME_ABOUT_LICENSES_EMBEDDED_H\n"
                    "\n"
                    "#include <stddef.h>\n"
                    "#include <stdint.h>\n"
                    "\n"
                    "/// One embedded About document: its NUL-terminated file "
                    "name and its byte\n"
                    "/// range in the blob.\n"
                    "typedef struct mano_about_embedded_license {\n"
                    "    const char *file;\n"
                    "    uint32_t offset;\n"
                    "    uint32_t raw_size;\n"
                    "} mano_about_embedded_license_t;\n"
                    "\n"
                    "extern const mano_about_embedded_license_t\n"
                    "    mano_about_embedded_licenses[];\n"
                    "extern const size_t mano_about_embedded_license_count;\n"
                    "extern const unsigned char mano_about_licenses_blob[];\n"
                    "extern const uint32_t mano_about_licenses_blob_size;\n"
                    "extern const uint32_t mano_about_licenses_raw_size;\n"
                    "\n"
                    "#endif // MANO_GAME_ABOUT_LICENSES_EMBEDDED_H\n";

                mano_deflate_buffer_t source;

                mano_deflate_buffer_init(&source);

                failed = mano_deflate_buffer_append_text(
                             &source,
                             "#include \"licenses_embedded.h\"\n"
                             "\n"
                             "#include <stddef.h>\n"
                             "#include <stdint.h>\n"
                             "\n"
                             "const unsigned char mano_about_licenses_blob[] = "
                             "{\n") != MANO_DEFLATE_OK;

                if (!failed) {
                    failed = mano_embed_append_byte_array(&source, blob.data,
                                                          blob.size) !=
                             MANO_DEFLATE_OK;
                }

                char number[32];

                if (!failed) {
                    snprintf(number, sizeof(number), "%llu",
                             (unsigned long long)raw_size);

                    failed =
                        mano_deflate_buffer_append_text(
                            &source,
                            "};\n\nconst uint32_t "
                            "mano_about_licenses_blob_size =\n"
                            "    (uint32_t)sizeof(mano_about_licenses_blob);\n"
                            "const uint32_t mano_about_licenses_raw_size = ") !=
                            MANO_DEFLATE_OK ||
                        mano_deflate_buffer_append_text(&source, number) !=
                            MANO_DEFLATE_OK ||
                        mano_deflate_buffer_append_text(&source, "u;\n\n") !=
                            MANO_DEFLATE_OK;
                }

                size_t table_offset = 0U;

                if (!failed) {
                    failed = mano_deflate_buffer_append_text(
                                 &source,
                                 "const mano_about_embedded_license_t\n"
                                 "    mano_about_embedded_licenses[] = {\n") !=
                             MANO_DEFLATE_OK;
                }

                for (size_t index = 0U; !failed && index < document_count;
                     ++index) {
                    snprintf(number, sizeof(number), "%lluu, %llu",
                             (unsigned long long)table_offset,
                             (unsigned long long)documents[index].size);

                    failed =
                        mano_deflate_buffer_append_text(&source, "    { ") !=
                            MANO_DEFLATE_OK ||
                        mano_embed_append_c_string(&source,
                                                   documents[index].name) !=
                            MANO_DEFLATE_OK ||
                        mano_deflate_buffer_append_text(&source, ", ") !=
                            MANO_DEFLATE_OK ||
                        mano_deflate_buffer_append_text(&source, number) !=
                            MANO_DEFLATE_OK ||
                        mano_deflate_buffer_append_text(&source, "u },\n") !=
                            MANO_DEFLATE_OK;

                    table_offset += documents[index].size;
                }

                if (!failed) {
                    failed =
                        mano_deflate_buffer_append_text(
                            &source,
                            "};\n\nconst size_t "
                            "mano_about_embedded_license_count =\n"
                            "    sizeof(mano_about_embedded_licenses) /\n"
                            "    sizeof(mano_about_embedded_licenses[0]);\n") !=
                        MANO_DEFLATE_OK;
                }

                if (!failed) {
                    const mano_embed_status_t header_written =
                        mano_embed_write_if_changed(
                            header_path, MANO_EMBED_LICENSES_HEADER,
                            sizeof(MANO_EMBED_LICENSES_HEADER) - 1U);

                    const mano_embed_status_t source_written =
                        mano_embed_write_if_changed(source_path,
                                                    (const char *)source.data,
                                                    source.size);

                    printf(
                        "embedded %llu About documents: %llu -> %llu bytes\n",
                        (unsigned long long)document_count,
                        (unsigned long long)raw_size,
                        (unsigned long long)blob.size);

                    failed = header_written != MANO_EMBED_OK ||
                             source_written != MANO_EMBED_OK;
                }

                free(blob.data);
                mano_deflate_buffer_free(&source);
            }

            free(raw);
        }
    }

    for (size_t index = 0U; index < document_count; ++index) {
        free(documents[index].data);
    }

    free(documents);

    return failed ? 1 : 0;
}
