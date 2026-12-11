#include <array>
#include <cstddef>
#include <cstdio>

#include "manotete/inference/cancel.h"
#include "manotete/inference/tts/model_loading.h"

namespace manotete::inference::tts {
using model::weight_load;
using ops::packed_weight;

namespace {
void load_convnext(model::gguf &ctx, const char *prefix,
                   conv_next_block &block) {
    static constexpr const char *parts[] = {
        ".dwconv.weight", ".dwconv.bias", ".norm.weight",
        ".norm.bias",     ".pw1.weight",  ".pw1.bias",
        ".pw2.weight",    ".pw2.bias",    ".gamma",
    };

    packed_weight *const weights[] = {
        &block.dwconv_w, &block.dwconv_b, &block.norm_w,
        &block.norm_b,   &block.pw1_w,    &block.pw1_b,
        &block.pw2_w,    &block.pw2_b,    &block.gamma,
    };

    for (std::size_t p = 0; p < sizeof(parts) / sizeof(parts[0]); ++p) {
        std::array<char, 128> name{};
        (void)std::snprintf(name.data(), name.size(), "%s%s", prefix, parts[p]);
        weight_load(ctx, name.data(), *weights[p]);
    }
}
} // namespace

void decoder_load(decoder &weights, model::gguf &ctx) {
    weight_load(ctx, "a.gen.wav.quant.first.codebook.weight",
                weights.quant_first_codebook);

    weight_load(ctx, "a.gen.wav.quant.first.out_proj.weight",
                weights.quant_first_out_proj);

    weight_load(ctx, "a.gen.wav.quant.rest.codebook.weight",
                weights.quant_rest_codebook);

    weight_load(ctx, "a.gen.wav.quant.rest.out_proj.weight",
                weights.quant_rest_out_proj);

    weight_load(ctx, "a.gen.wav.pre_conv.weight", weights.pre_conv_w);
    weight_load(ctx, "a.gen.wav.pre_conv.bias", weights.pre_conv_b);

    weight_load(ctx, "a.gen.wav.tfm.in_proj.weight",
                weights.transformer_in_proj_w);

    weight_load(ctx, "a.gen.wav.tfm.in_proj.bias",
                weights.transformer_in_proj_b);

    for (int i = 0; i < weights.transformer_n_layer; ++i) {
        check_cancelled();

        transformer_layer &layer = weights.transformer_layers[i];
        std::array<char, 128> name{};

        (void)std::snprintf(name.data(), name.size(),
                            "a.gen.wav.tfm.blk.%d.ln1.weight", i);

        weight_load(ctx, name.data(), layer.ln1_w);

        (void)std::snprintf(name.data(), name.size(),
                            "a.gen.wav.tfm.blk.%d.ln2.weight", i);

        weight_load(ctx, name.data(), layer.ln2_w);

        static constexpr const char *parts[] = {
            ".attn_q.weight",   ".attn_k.weight",   ".attn_v.weight",
            ".attn_out.weight", ".ffn_gate.weight", ".ffn_up.weight",
            ".ffn_down.weight", ".ls1.weight",      ".ls2.weight",
        };

        packed_weight *const layer_weights[] = {
            &layer.attn_q_w,   &layer.attn_k_w,   &layer.attn_v_w,
            &layer.attn_out_w, &layer.ffn_gate_w, &layer.ffn_up_w,
            &layer.ffn_down_w, &layer.ls1_w,      &layer.ls2_w,
        };

        for (std::size_t p = 0; p < sizeof(parts) / sizeof(parts[0]); ++p) {
            (void)std::snprintf(name.data(), name.size(),
                                "a.gen.wav.tfm.blk.%d%s", i, parts[p]);

            weight_load(ctx, name.data(), *layer_weights[p]);
        }
    }

    weight_load(ctx, "a.gen.wav.tfm.output_norm.weight",
                weights.transformer_output_norm_w);

    weight_load(ctx, "a.gen.wav.tfm.out_proj.weight",
                weights.transformer_out_proj_w);

    weight_load(ctx, "a.gen.wav.tfm.out_proj.bias",
                weights.transformer_out_proj_b);

    for (int i = 0; i < weights.up_n_block; ++i) {
        check_cancelled();

        std::array<char, 128> name{};

        (void)std::snprintf(name.data(), name.size(),
                            "a.gen.wav.up.blk.%d.conv.weight", i);

        weight_load(ctx, name.data(), weights.up[i].conv_w);

        (void)std::snprintf(name.data(), name.size(),
                            "a.gen.wav.up.blk.%d.conv.bias", i);

        weight_load(ctx, name.data(), weights.up[i].conv_b);
        (void)std::snprintf(name.data(), name.size(), "a.gen.wav.up.blk.%d", i);
        load_convnext(ctx, name.data(), weights.up[i].convnext);
    }

    weight_load(ctx, "a.gen.wav.dac.entry.weight", weights.dac_entry_w);
    weight_load(ctx, "a.gen.wav.dac.entry.bias", weights.dac_entry_b);

    for (int i = 0; i < weights.dac_n_block; ++i) {
        check_cancelled();

        dac_block &block = weights.dac[i];
        std::array<char, 128> name{};

        (void)std::snprintf(name.data(), name.size(),
                            "a.gen.wav.dac.blk.%d.snake.alpha", i);

        weight_load(ctx, name.data(), block.act_alpha);

        (void)std::snprintf(name.data(), name.size(),
                            "a.gen.wav.dac.blk.%d.snake.beta", i);

        weight_load(ctx, name.data(), block.act_beta);

        (void)std::snprintf(name.data(), name.size(),
                            "a.gen.wav.dac.blk.%d.conv.weight", i);

        weight_load(ctx, name.data(), block.conv_w);

        (void)std::snprintf(name.data(), name.size(),
                            "a.gen.wav.dac.blk.%d.conv.bias", i);

        weight_load(ctx, name.data(), block.conv_b);

        for (int r = 0; r < weights.dac_n_res; ++r) {
            residual_unit &res = block.res[r];

            static constexpr const char *parts[] = {
                ".act1.alpha", ".act1.beta", ".conv1.weight", ".conv1.bias",
                ".act2.alpha", ".act2.beta", ".conv2.weight", ".conv2.bias",
            };

            packed_weight *const res_weights[] = {
                &res.act1_alpha, &res.act1_beta, &res.conv1_w, &res.conv1_b,
                &res.act2_alpha, &res.act2_beta, &res.conv2_w, &res.conv2_b,
            };

            for (std::size_t p = 0; p < sizeof(parts) / sizeof(parts[0]); ++p) {
                (void)std::snprintf(name.data(), name.size(),
                                    "a.gen.wav.dac.blk.%d.res.%d%s", i, r,
                                    parts[p]);

                weight_load(ctx, name.data(), *res_weights[p]);
            }
        }
    }

    weight_load(ctx, "a.gen.wav.dac.post_snake.alpha",
                weights.post_snake_alpha);

    weight_load(ctx, "a.gen.wav.dac.post_snake.beta", weights.post_snake_beta);

    weight_load(ctx, "a.gen.wav.dac.post_conv.weight", weights.post_conv_w);

    weight_load(ctx, "a.gen.wav.dac.post_conv.bias", weights.post_conv_b);
}
} // namespace manotete::inference::tts
