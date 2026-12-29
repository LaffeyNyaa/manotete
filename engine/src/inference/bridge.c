#include "manotete/engine/inference/bridge.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/term.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/inference/bridge_types.h"
#include "manotete/engine/inference/module_abi.h"
#include "manotete/engine/inference/module_abi_types.h"

// The glossary handed to the module: the ABI wants one fixed-size blob per
// term, so the list owns a block of them and the bridge builds it per call.
typedef struct mano_term_list {
    mano_term_t *items;
    size_t count;
    size_t capacity;
} mano_term_list_t;

struct mano_bridge {
    char *module_path;
    char *translation_path;
    SDL_SharedObject *module;
    mano_create_translation_fn_t create_translation;
    mano_destroy_fn_t destroy;
    mano_free_fn_t free_memory;
    mano_load_translation_fn_t load_translation;
    mano_unload_translation_fn_t unload_translation;
    mano_translate_fn_t translate;
    mano_set_log_fn_t set_log;
    struct mano_inference *handle;
    bool translation_loaded;
};

static void release_term_list(mano_term_list_t *list) {
    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static bool fill_term_list(const mano_glossary_term_t *terms, size_t term_count,
                           mano_term_list_t *list) {
    if (term_count == 0U) {
        return true;
    }

    if (term_count > SIZE_MAX / sizeof(mano_term_t)) {
        return false;
    }

    mano_term_t *items = calloc(term_count, sizeof(mano_term_t));

    if (items == NULL) {
        return false;
    }

    for (size_t index = 0U; index < term_count; ++index) {
        mano_module_abi_copy_term_text(
            items[index].source, sizeof(items[index].source),
            terms[index].source, terms[index].source_size);

        mano_module_abi_copy_term_text(
            items[index].target, sizeof(items[index].target),
            terms[index].target, terms[index].target_size);
    }

    list->items = items;
    list->count = term_count;
    list->capacity = term_count;
    return true;
}

static char *copy_text(const char *text, size_t size) {
    if (size == SIZE_MAX) {
        return NULL;
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (size > 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return copy;
}

// SDL hands every symbol back as one generic function pointer; each slot has
// the export's exact signature. The address is copied bytewise into the slot
// because dereferencing it through another function pointer type would violate
// the aliasing rules, while the copy only relies on both representations having
// the same size. A missing or mismatched symbol leaves the slot NULL.
static void load_function(SDL_SharedObject *module, const char *name,
                          void *slot, size_t slot_size) {
    const SDL_FunctionPointer address = SDL_LoadFunction(module, name);

    if (address == NULL || slot_size != sizeof(address)) {
        memset(slot, 0, slot_size);
        return;
    }

    memcpy(slot, &address, sizeof(address));
}

static void close_module(mano_bridge_t *bridge) {
    if (bridge->handle != NULL) {
        if (bridge->translation_loaded) {
            bridge->unload_translation(bridge->handle);
        }

        bridge->destroy(bridge->handle);
        bridge->handle = NULL;
        bridge->translation_loaded = false;
    }

    if (bridge->module != NULL) {
        SDL_UnloadObject(bridge->module);
        bridge->module = NULL;
    }
}

bool mano_bridge_translation_available(void) {
    const mano_text_result_t module =
        mano_module_abi_locate(MANO_INFERENCE_MODULE_NAME);

    const mano_text_result_t model =
        mano_module_abi_locate(MANO_INFERENCE_TRANSLATION_MODEL);

    const bool available = module.status == MANO_OK && model.status == MANO_OK;

    free(module.text);
    free(model.text);
    return available;
}

void mano_bridge_destroy(mano_bridge_t *bridge) {
    if (bridge == NULL) {
        return;
    }

    close_module(bridge);
    free(bridge->module_path);
    free(bridge->translation_path);
    free(bridge);
}

mano_bridge_result_t mano_bridge_translation_only(mano_cancelled_fn_t cancelled,
                                                  void *cancelled_user) {
    mano_bridge_result_t result = {
        .status = MANO_ERR_ALLOC,
        .bridge = NULL,
    };

    mano_bridge_t *bridge = calloc(1U, sizeof(mano_bridge_t));

    if (bridge == NULL) {
        return result;
    }

    const mano_text_result_t module =
        mano_module_abi_locate(MANO_INFERENCE_MODULE_NAME);

    if (module.status != MANO_OK) {
        mano_bridge_destroy(bridge);
        result.status = module.status;
        return result;
    }

    const mano_text_result_t model =
        mano_module_abi_locate(MANO_INFERENCE_TRANSLATION_MODEL);

    if (model.status != MANO_OK) {
        free(module.text);
        mano_bridge_destroy(bridge);
        result.status = model.status;
        return result;
    }

    bridge->module_path = module.text;
    bridge->translation_path = model.text;
    bridge->module = SDL_LoadObject(bridge->module_path);

    if (bridge->module == NULL) {
        mano_bridge_destroy(bridge);
        result.status = MANO_ERR_IO;
        return result;
    }

    load_function(bridge->module, "mano_create_translation",
                  &bridge->create_translation,
                  sizeof(bridge->create_translation));

    load_function(bridge->module, "mano_destroy", &bridge->destroy,
                  sizeof(bridge->destroy));

    load_function(bridge->module, "mano_free", &bridge->free_memory,
                  sizeof(bridge->free_memory));

    load_function(bridge->module, "mano_load_translation",
                  &bridge->load_translation, sizeof(bridge->load_translation));

    load_function(bridge->module, "mano_unload_translation",
                  &bridge->unload_translation,
                  sizeof(bridge->unload_translation));

    load_function(bridge->module, "mano_translate", &bridge->translate,
                  sizeof(bridge->translate));

    load_function(bridge->module, "mano_set_log", &bridge->set_log,
                  sizeof(bridge->set_log));

    if (bridge->create_translation == NULL || bridge->destroy == NULL ||
        bridge->free_memory == NULL || bridge->load_translation == NULL ||
        bridge->unload_translation == NULL || bridge->translate == NULL) {
        mano_bridge_destroy(bridge);
        result.status = MANO_ERR_STATE;
        return result;
    }

    if (bridge->set_log != NULL) {
        bridge->set_log(mano_module_abi_log_trampoline, NULL);
    }

    mano_cancel_gate_t gate = {cancelled, cancelled_user};

    bridge->handle = bridge->create_translation(
        bridge->translation_path, MANO_INFERENCE_GPU_LAYERS,
        mano_module_abi_cancel_trampoline, &gate);

    if (bridge->handle == NULL) {
        mano_bridge_destroy(bridge);
        result.status = MANO_ERR_STATE;
        return result;
    }

    bridge->translation_loaded = true;
    result.status = MANO_OK;
    result.bridge = bridge;
    return result;
}

bool mano_bridge_load_translation(mano_bridge_t *bridge,
                                  mano_cancelled_fn_t cancelled,
                                  void *cancelled_user) {
    if (bridge == NULL || bridge->handle == NULL ||
        bridge->translation_path == NULL) {
        return false;
    }

    if (bridge->translation_loaded) {
        return true;
    }

    mano_cancel_gate_t gate = {cancelled, cancelled_user};

    bridge->translation_loaded = bridge->load_translation(
        bridge->handle, bridge->translation_path, MANO_INFERENCE_GPU_LAYERS,
        mano_module_abi_cancel_trampoline, &gate);

    return bridge->translation_loaded;
}

bool mano_bridge_translation_ready(const mano_bridge_t *bridge) {
    return bridge != NULL && bridge->translation_loaded;
}

mano_text_result_t
mano_bridge_translate(mano_bridge_t *bridge, const char *text, size_t text_size,
                      const char *target_language, size_t target_language_size,
                      const mano_glossary_term_t *terms, size_t term_count,
                      mano_cancelled_fn_t cancelled, void *cancelled_user) {
    mano_text_result_t result = {
        .status = MANO_ERR_INVALID,
        .text = NULL,
    };

    if (bridge == NULL || target_language == NULL ||
        target_language_size == 0U || (terms == NULL && term_count > 0U) ||
        (text == NULL && text_size > 0U)) {
        return result;
    }

    if (!bridge->translation_loaded) {
        result.status = MANO_ERR_STATE;
        return result;
    }

    char *source =
        copy_text(text == NULL ? "" : text, text == NULL ? 0U : text_size);

    char *language = copy_text(target_language, target_language_size);

    if (source == NULL || language == NULL) {
        free(source);
        free(language);
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    mano_term_list_t term_list = {NULL, 0U, 0U};

    if (!fill_term_list(terms, term_count, &term_list)) {
        free(source);
        free(language);
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    mano_cancel_gate_t gate = {cancelled, cancelled_user};
    char *translated = NULL;

    const bool succeeded = bridge->translate(
        bridge->handle, source, language, term_list.items, term_list.count,
        mano_module_abi_cancel_trampoline, &gate, &translated);

    release_term_list(&term_list);
    free(source);
    free(language);

    if (!succeeded) {
        if (translated != NULL) {
            bridge->free_memory(translated);
        }

        result.status = MANO_ERR_STATE;
        return result;
    }

    // A successful call without text is still an answer: the caller receives
    // an empty, freed-by-the-caller block rather than a failure.
    if (translated == NULL) {
        char *empty = copy_text("", 0U);

        if (empty == NULL) {
            result.status = MANO_ERR_ALLOC;
            return result;
        }

        result.status = MANO_OK;
        result.text = empty;
        return result;
    }

    const size_t translated_size = strlen(translated);
    char *copy = copy_text(translated, translated_size);

    bridge->free_memory(translated);

    if (copy == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    result.status = MANO_OK;
    result.text = copy;
    return result;
}
