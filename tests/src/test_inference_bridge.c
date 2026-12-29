#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/inference/log_forward.h"
#include "manotete/engine/inference/module_abi.h"
#include "manotete/engine/inference/module_abi_types.h"
#include "manotete/tests/test_harness.h"

#include "locales_embedded.h"

static void check_stage_keys(void) {
    MANO_CHECK_EQ_STR(mano_i18n_embedded_key_logInferenceModelPathMissing,
                      mano_log_stage_key(MANO_LOG_STAGE_MODEL_PATH_MISSING));

    MANO_CHECK_EQ_STR(mano_i18n_embedded_key_logInferenceGgufParsed,
                      mano_log_stage_key(MANO_LOG_STAGE_GGUF_PARSED));

    MANO_CHECK_EQ_STR(
        mano_i18n_embedded_key_logInferenceTranslationGpuAttached,
        mano_log_stage_key(MANO_LOG_STAGE_TRANSLATION_GPU_ATTACHED));

    MANO_CHECK_EQ_STR(
        mano_i18n_embedded_key_logInferenceTranslationRequestInvalid,
        mano_log_stage_key(MANO_LOG_STAGE_TRANSLATION_REQUEST_INVALID));

    MANO_CHECK_EQ_STR(
        mano_i18n_embedded_key_logInferenceGpuDeviceCreateFailed,
        mano_log_stage_key(MANO_LOG_STAGE_GPU_DEVICE_CREATE_FAILED));

    MANO_CHECK(mano_log_stage_key((mano_log_stage_t)99) == NULL);
}

static void check_copy_term_text(void) {
    char field[8];
    memset(field, 'x', sizeof(field));

    mano_module_abi_copy_term_text(field, sizeof(field), "abc", 3U);
    MANO_CHECK_EQ_STR("abc", field);

    mano_module_abi_copy_term_text(field, sizeof(field), "abcdefghij", 10U);
    MANO_CHECK_EQ_STR("abcdefg", field);

    mano_module_abi_copy_term_text(field, sizeof(field), NULL, 0U);
    MANO_CHECK_EQ_STR("", field);

    memset(field, 'x', sizeof(field));
    mano_module_abi_copy_term_text(field, 0U, "abc", 3U);
    MANO_CHECK(memcmp(field, "xxxxxxxx", sizeof(field)) == 0);
    mano_module_abi_copy_term_text(NULL, sizeof(field), "abc", 3U);
}

static bool always_cancel(void *user) { return user != NULL; }

static void check_cancel_gate(void) {
    MANO_CHECK(!mano_module_abi_cancel_trampoline(NULL));

    const mano_cancel_gate_t empty = {NULL, NULL};
    MANO_CHECK(!mano_module_abi_cancel_trampoline((void *)&empty));

    int context = 1;
    const mano_cancel_gate_t gate = {always_cancel, &context};
    MANO_CHECK(mano_module_abi_cancel_trampoline((void *)&gate));
}

static void check_locate(void) {
    MANO_CHECK_EQ_INT(MANO_ERR_INVALID, mano_module_abi_locate(NULL).status);

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID, mano_module_abi_locate("").status);

    const mano_text_result_t missing =
        mano_module_abi_locate("manotete-missing-inference-file-xyz");

    MANO_CHECK_EQ_INT(MANO_ERR_NOT_FOUND, missing.status);
    MANO_CHECK(missing.text == NULL);
}

void mano_tests_inference_bridge(void) {
    check_stage_keys();
    check_copy_term_text();
    check_cancel_gate();
    check_locate();
}
