#ifndef MANO_INFERENCE_TRANSLATE_GPU_ATTACH_H
#define MANO_INFERENCE_TRANSLATE_GPU_ATTACH_H

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/translate/translator.h"

/// Binds the device the translator attaches its buffers to. The device must
/// outlive the translator.
void mano_translator_gpu_bind_device(mano_translator_t *translator,
                                     mano_device_t *device);

#endif // MANO_INFERENCE_TRANSLATE_GPU_ATTACH_H
