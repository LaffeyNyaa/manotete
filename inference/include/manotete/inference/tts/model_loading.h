#pragma once

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/model/weights.h"
#include "manotete/inference/tts/weights.h"

namespace manotete::inference::tts {

/** Loads one transformer block's nine packed tensors and its q/k norms. */
void block_load(model::gguf &ctx, const char *const *parts,
                const char *q_norm_part, const char *k_norm_part,
                model::transformer_block &layer, int index);

void predictor_load(predictor &pred, model::gguf &ctx);

void decoder_load(decoder &weights, model::gguf &ctx);

void speaker_encoder_load(speaker_encoder &spk, model::gguf &ctx);

} // namespace manotete::inference::tts
