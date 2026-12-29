#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if !defined(_WIN32)

#include "manotete/engine/core/hash.h"
#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/gl_program_cache.h"
#include "manotete/tests/test_harness.h"

static const char *stub_get_string(uint32_t name) {
    if (name == MANO_GL_VERSION) {
        return "4.4";
    }

    if (name == MANO_GL_RENDERER_NAME) {
        return "stub renderer";
    }

    return NULL;
}

static void check_fingerprint(void) {
    mano_gl_api_t api = {0};
    api.get_string = stub_get_string;

    const char *vertex = "vertex";
    const char *fragment = "fragment";

    uint64_t expected = mano_hash_fnv1a_bytes(
        MANO_GL_PROGRAM_CACHE_FORMAT, sizeof(MANO_GL_PROGRAM_CACHE_FORMAT) - 1U,
        MANO_HASH_FNV1A_OFFSET);

    expected = mano_hash_fnv1a_bytes(vertex, 6U, expected);
    expected = mano_hash_fnv1a_bytes(fragment, 8U, expected);
    expected = mano_hash_fnv1a_bytes("4.4", 3U, expected);
    expected = mano_hash_fnv1a_bytes("stub renderer", 13U, expected);

    const uint64_t actual =
        mano_gl_program_cache_fingerprint(&api, vertex, 6U, fragment, 8U);

    MANO_CHECK_EQ_UINT(expected, actual);

    MANO_CHECK(actual != mano_gl_program_cache_fingerprint(&api, vertex, 6U,
                                                           "other", 5U));

    MANO_CHECK(mano_gl_program_cache_fingerprint(NULL, vertex, 6U, fragment,
                                                 8U) != actual);
}

static void check_parse_meta(void) {
    const uint64_t identity = 0x0123456789ABCDEFULL;
    const char *meta = "manoteteglsl2 0123456789abcdef 3 1024\n";
    uint32_t format = 0U;
    int length = 0;

    MANO_CHECK(mano_gl_program_cache_parse_meta(meta, strlen(meta), identity,
                                                &format, &length));

    MANO_CHECK_EQ_UINT(3U, format);
    MANO_CHECK_EQ_INT(1024, length);

    format = 0U;
    length = 0;

    MANO_CHECK(!mano_gl_program_cache_parse_meta(
        meta, strlen(meta), identity + 1U, &format, &length));

    MANO_CHECK(!mano_gl_program_cache_parse_meta("manoteteglsl2", 13U, identity,
                                                 &format, &length));

    MANO_CHECK(!mano_gl_program_cache_parse_meta(meta, strlen(meta), identity,
                                                 NULL, &length));
}

#endif

void mano_tests_gpu_gl(void) {
#if !defined(_WIN32)
    check_fingerprint();
    check_parse_meta();
#endif
}
