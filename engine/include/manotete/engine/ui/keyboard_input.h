#ifndef MANO_ENGINE_UI_KEYBOARD_INPUT_H
#define MANO_ENGINE_UI_KEYBOARD_INPUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/keyboard_input_types.h"
#include "manotete/engine/ui/widget_common.h"

/// Per-frame keyboard events and input-method text. The handle is opaque and
/// owned by `mano_frame_t`.
typedef struct mano_keyboard_input mano_keyboard_input_t;

/// @return An empty input object, or NULL when it cannot be allocated.
mano_keyboard_input_t *mano_keyboard_input_create(void);

/// Releases `input` and the buffers it holds; NULL is a no-op.
void mano_keyboard_input_destroy(mano_keyboard_input_t *input);

/// Swaps in the buffers queued since the previous frame, keeping the
/// allocations from the last frame that typed: the blocks `input` held move
/// into `values`, which the caller empties for the next frame.
/// @param input Input object to fill.
/// @param values Queued values; receives the previous frame's emptied blocks.
void mano_keyboard_input_swap(mano_keyboard_input_t *input,
                              mano_keyboard_values_t *values);

/// @return True for the first non-repeated press of `keycode`, which is then
/// removed so a later caller cannot consume it again.
bool mano_keyboard_input_consume_key(mano_keyboard_input_t *input,
                                     uint32_t keycode);

/// Whether this frame's key events should restart the caret blink: a repeated
/// key or a bare modifier press does not count as typing.
bool mano_keyboard_input_caret_restart(const mano_keyboard_input_t *input);

/// Replaces the queued key presses with a copy of `items`.
void mano_keyboard_input_set_keys(mano_keyboard_input_t *input,
                                  const mano_key_event_t *items, size_t count);

/// Replaces the committed text with a copy of `text`.
void mano_keyboard_input_set_text_input(mano_keyboard_input_t *input,
                                        const char *text, size_t size);

/// Replaces the provisional composition with a copy of `text`.
void mano_keyboard_input_set_composition(mano_keyboard_input_t *input,
                                         const char *text, size_t size);

/// Drops the committed text after a field has consumed it.
void mano_keyboard_input_clear_text_input(mano_keyboard_input_t *input);

/// Drops every queued key press.
void mano_keyboard_input_clear_keys(mano_keyboard_input_t *input);

/// @param input Input object to read; NULL yields NULL and zero.
/// @param count Receives the number of queued key presses.
/// @return The queued key presses, borrowed until the next frame swap.
const mano_key_event_t *
mano_keyboard_input_keys(const mano_keyboard_input_t *input, size_t *count);

/// @param input Input object to read; NULL yields NULL and zero.
/// @param size Receives the byte length of the committed text.
/// @return The committed text, borrowed and NUL-terminated; never NULL.
const char *mano_keyboard_input_text_input(const mano_keyboard_input_t *input,
                                           size_t *size);

/// @param input Input object to read; NULL yields NULL and zero.
/// @param size Receives the byte length of the provisional composition.
/// @return The provisional composition, borrowed and NUL-terminated; never
/// NULL.
const char *mano_keyboard_input_composition(const mano_keyboard_input_t *input,
                                            size_t *size);

/// Frees the three blocks `values` owns and zeroes it; NULL is a no-op.
void mano_keyboard_values_release(mano_keyboard_values_t *values);

#endif // MANO_ENGINE_UI_KEYBOARD_INPUT_H
