#include "manotete/engine/ui/keyboard_input.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/ui/keyboard_input_types.h"
#include "manotete/engine/ui/widget_common.h"

struct mano_keyboard_input {
    mano_keyboard_values_t values;
};

static bool copy_text(char **target, size_t *target_size,
                      size_t *target_capacity, const char *text, size_t size) {
    if (text == NULL) {
        size = 0U;
    }

    if (size + 1U > *target_capacity) {
        char *grown = realloc(*target, size + 1U);

        if (grown == NULL) {
            return false;
        }

        *target = grown;
        *target_capacity = size + 1U;
    }

    if (size > 0U) {
        memcpy(*target, text, size);
    }

    (*target)[size] = '\0';
    *target_size = size;
    return true;
}

static bool copy_keys(mano_keyboard_values_t *values,
                      const mano_key_event_t *items, size_t count) {
    if (items == NULL) {
        count = 0U;
    }

    if (count > values->keys_capacity) {
        mano_key_event_t *grown = realloc(values->keys, count * sizeof(*grown));

        if (grown == NULL) {
            return false;
        }

        values->keys = grown;
        values->keys_capacity = count;
    }

    if (count > 0U) {
        memcpy(values->keys, items, count * sizeof(*items));
    }

    values->keys_count = count;
    return true;
}

mano_keyboard_input_t *mano_keyboard_input_create(void) {
    return calloc(1U, sizeof(mano_keyboard_input_t));
}

void mano_keyboard_input_destroy(mano_keyboard_input_t *input) {
    if (input == NULL) {
        return;
    }

    mano_keyboard_values_release(&input->values);
    free(input);
}

void mano_keyboard_input_swap(mano_keyboard_input_t *input,
                              mano_keyboard_values_t *values) {
    if (input == NULL || values == NULL) {
        return;
    }

    const mano_keyboard_values_t previous = input->values;

    input->values = *values;
    *values = previous;
}

bool mano_keyboard_input_consume_key(mano_keyboard_input_t *input,
                                     uint32_t keycode) {
    if (input == NULL) {
        return false;
    }

    mano_keyboard_values_t *values = &input->values;

    for (size_t index = 0U; index < values->keys_count; ++index) {
        const mano_key_event_t *event = &values->keys[index];

        if (!event->repeat && event->keycode == keycode) {
            memmove(&values->keys[index], &values->keys[index + 1U],
                    (values->keys_count - index - 1U) *
                        sizeof(mano_key_event_t));

            values->keys_count--;
            return true;
        }
    }

    return false;
}

bool mano_keyboard_input_caret_restart(const mano_keyboard_input_t *input) {
    if (input == NULL) {
        return false;
    }

    const mano_keyboard_values_t *values = &input->values;

    for (size_t index = 0U; index < values->keys_count; ++index) {
        const mano_key_event_t *key = &values->keys[index];

        if (key->repeat) {
            continue;
        }

        switch (key->keycode) {
        case SDLK_LCTRL:
        case SDLK_RCTRL:
        case SDLK_LSHIFT:
        case SDLK_RSHIFT:
        case SDLK_LALT:
        case SDLK_RALT:
        case SDLK_LGUI:
        case SDLK_RGUI:
        case SDLK_MODE:
            break;
        default:
            return true;
        }
    }

    return false;
}

void mano_keyboard_input_set_keys(mano_keyboard_input_t *input,
                                  const mano_key_event_t *items, size_t count) {
    if (input == NULL) {
        return;
    }

    (void)copy_keys(&input->values, items, count);
}

void mano_keyboard_input_set_text_input(mano_keyboard_input_t *input,
                                        const char *text, size_t size) {
    if (input == NULL) {
        return;
    }

    mano_keyboard_values_t *values = &input->values;

    (void)copy_text(&values->text_input, &values->text_input_size,
                    &values->text_input_capacity, text, size);
}

void mano_keyboard_input_set_composition(mano_keyboard_input_t *input,
                                         const char *text, size_t size) {
    if (input == NULL) {
        return;
    }

    mano_keyboard_values_t *values = &input->values;

    (void)copy_text(&values->composition, &values->composition_size,
                    &values->composition_capacity, text, size);
}

void mano_keyboard_input_clear_text_input(mano_keyboard_input_t *input) {
    if (input == NULL) {
        return;
    }

    mano_keyboard_values_t *values = &input->values;

    values->text_input_size = 0U;

    if (values->text_input != NULL) {
        values->text_input[0] = '\0';
    }
}

void mano_keyboard_input_clear_keys(mano_keyboard_input_t *input) {
    if (input == NULL) {
        return;
    }

    input->values.keys_count = 0U;
}

const mano_key_event_t *
mano_keyboard_input_keys(const mano_keyboard_input_t *input, size_t *count) {
    if (count != NULL) {
        *count = 0U;
    }

    if (input == NULL) {
        return NULL;
    }

    if (count != NULL) {
        *count = input->values.keys_count;
    }

    return input->values.keys;
}

const char *mano_keyboard_input_text_input(const mano_keyboard_input_t *input,
                                           size_t *size) {
    if (size != NULL) {
        *size = 0U;
    }

    if (input == NULL) {
        return NULL;
    }

    if (size != NULL) {
        *size = input->values.text_input_size;
    }

    return input->values.text_input != NULL ? input->values.text_input : "";
}

const char *mano_keyboard_input_composition(const mano_keyboard_input_t *input,
                                            size_t *size) {
    if (size != NULL) {
        *size = 0U;
    }

    if (input == NULL) {
        return NULL;
    }

    if (size != NULL) {
        *size = input->values.composition_size;
    }

    return input->values.composition != NULL ? input->values.composition : "";
}

void mano_keyboard_values_release(mano_keyboard_values_t *values) {
    if (values == NULL) {
        return;
    }

    free(values->keys);
    free(values->text_input);
    free(values->composition);
    memset(values, 0, sizeof(*values));
}
