#ifndef MANO_INFERENCE_SESSION_H
#define MANO_INFERENCE_SESSION_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/api_types.h"
#include "manotete/inference/status.h"
#include "manotete/inference/text/tokenizer.h"
#include "manotete/inference/translate/translator.h"

/// Compute bytes kept outside the renderer reserve.
#define MANO_TRANSLATION_COMPUTE_BYTES (128U * 1024U * 1024U)

/// Creates a session; the device is released last so it outlives every model.
struct mano_inference *mano_inference_create(void);

/// Destroys the session; accepts NULL.
void mano_inference_destroy(struct mano_inference *inference);

/// @return True once a lost device was reported; no further work runs.
bool mano_inference_device_lost(struct mano_inference *inference);

/// @return Bytes the model may claim after the renderer reserve.
size_t mano_inference_prepare_device(struct mano_inference *inference,
                                     int32_t gpu_layers);

/// Translation layers that fit beside what the session already holds.
uint32_t mano_inference_translation_plan(struct mano_inference *inference,
                                         const mano_translator_t *model);

/// Loads the translator and tokenizer from the given GGUF path.
/// @param path NUL-terminated GGUF file path.
mano_status_t
mano_inference_load_translation_weights(struct mano_inference *inference,
                                        const char *path);

/// Attaches pending translation weights to the device and commits them.
mano_status_t
mano_inference_attach_translation(struct mano_inference *inference,
                                  int32_t gpu_layers);

/// Checks cancellation and records the ready stage after a load.
mano_status_t
mano_inference_finish_translation_load(struct mano_inference *inference);

void mano_inference_unload_translation(struct mano_inference *inference);

bool mano_inference_has_translation(struct mano_inference *inference);
bool mano_inference_has_translation_tokenizer(struct mano_inference *inference);

mano_translator_t *mano_inference_translation(struct mano_inference *inference);

mano_text_tokenizer_t *
mano_inference_translation_tokenizer(struct mano_inference *inference);

#endif // MANO_INFERENCE_SESSION_H
