#include <cstddef>
#include <new>

#include "manotete/inference/cancel.h"
#include "manotete/inference/tts/model_loading.h"
#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {
namespace {

constexpr const char *predictor_parts[] = {
    "a.gen.code.blk.%d.ln1.weight",      "a.gen.code.blk.%d.attn_q.weight",
    "a.gen.code.blk.%d.attn_k.weight",   "a.gen.code.blk.%d.attn_v.weight",
    "a.gen.code.blk.%d.attn_out.weight", "a.gen.code.blk.%d.ln2.weight",
    "a.gen.code.blk.%d.ffn_gate.weight", "a.gen.code.blk.%d.ffn_up.weight",
    "a.gen.code.blk.%d.ffn_down.weight",
};

} // namespace

void predictor_load(predictor &pred, model::gguf &ctx) {
    weight_load(ctx, "a.gen.code.output_norm.weight", pred.code_norm);
    weight_load(ctx, "a.gen.code.embd.weight", pred.embd);
    weight_load(ctx, "a.gen.code.head.weight", pred.head);
    weight_load(ctx, "a.gen.code.out_embd.weight", pred.out_embd);

    if (ctx.find_tensor("a.gen.code.proj_in.weight")) {
        weight_load(ctx, "a.gen.code.proj_in.weight", pred.proj_in_w);
        weight_load(ctx, "a.gen.code.proj_in.bias", pred.proj_in_b);
    }

    for (int i = 0; i < pred.n_layer; ++i) {
        check_cancelled();

        block_load(ctx, predictor_parts, "a.gen.code.blk.%d.attn_q_norm.weight",
                   "a.gen.code.blk.%d.attn_k_norm.weight", pred.layers[i], i);

        if (pred.kv[i].init(pred.n_head_kv, codebooks + 1, pred.head_dim) !=
            0) {
            throw std::bad_alloc();
        }
    }
}

} // namespace manotete::inference::tts
