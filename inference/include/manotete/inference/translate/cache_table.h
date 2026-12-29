#ifndef MANO_INFERENCE_TRANSLATE_CACHE_TABLE_H
#define MANO_INFERENCE_TRANSLATE_CACHE_TABLE_H

#include <stdint.h>

#include "manotete/inference/ops/attention.h"

/// `mano_model_view_t.caches` carries a borrowed cache table whose layout the
/// model state owns; the GPU layer reads one layer's position through this
/// accessor instead of depending on that layout.
/// @param caches Cache table carried by the model view.
/// @param index Decoder layer index.
/// @return Cached position count for `index`, or zero when unavailable.
int mano_translate_cached_n_kv(const mano_kv_cache_t *caches, uint32_t index);

/// Advances one layer's cached position by `delta` after a GPU kv_append.
void mano_translate_cache_advance(const mano_kv_cache_t *caches, uint32_t index,
                                  int delta);

#endif // MANO_INFERENCE_TRANSLATE_CACHE_TABLE_H
