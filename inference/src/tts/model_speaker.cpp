#include <array>
#include <cstddef>
#include <cstdio>

#include "manotete/inference/cancel.h"
#include "manotete/inference/tts/model_loading.h"

namespace manotete::inference::tts {
using model::weight_load;

void speaker_encoder_load(speaker_encoder &spk, model::gguf &ctx) {
    weight_load(ctx, "a.conv1d.0.weight", spk.conv1_w);
    weight_load(ctx, "a.conv1d.0.bias", spk.conv1_b);

    for (int i = 0; i < 3; ++i) {
        check_cancelled();

        speaker_encoder_block &block = spk.blocks[i];
        std::array<char, 96> name{};

        (void)std::snprintf(name.data(), name.size(),
                            "a.blk.%d.conv_pw1.weight", i + 1);

        weight_load(ctx, name.data(), block.conv_pw1_w);

        (void)std::snprintf(name.data(), name.size(), "a.blk.%d.conv_pw1.bias",
                            i + 1);

        weight_load(ctx, name.data(), block.conv_pw1_b);

        for (int r = 0; r < 7; ++r) {
            (void)std::snprintf(name.data(), name.size(),
                                "a.blk.%d.res2.%d.weight", i + 1, r);

            weight_load(ctx, name.data(), block.res2_w[r]);

            (void)std::snprintf(name.data(), name.size(),
                                "a.blk.%d.res2.%d.bias", i + 1, r);

            weight_load(ctx, name.data(), block.res2_b[r]);
        }

        (void)std::snprintf(name.data(), name.size(),
                            "a.blk.%d.conv_pw2.weight", i + 1);

        weight_load(ctx, name.data(), block.conv_pw2_w);

        (void)std::snprintf(name.data(), name.size(), "a.blk.%d.conv_pw2.bias",
                            i + 1);

        weight_load(ctx, name.data(), block.conv_pw2_b);

        (void)std::snprintf(name.data(), name.size(),
                            "a.blk.%d.se_conv1.weight", i + 1);

        weight_load(ctx, name.data(), block.se_conv1_w);

        (void)std::snprintf(name.data(), name.size(), "a.blk.%d.se_conv1.bias",
                            i + 1);

        weight_load(ctx, name.data(), block.se_conv1_b);

        (void)std::snprintf(name.data(), name.size(),
                            "a.blk.%d.se_conv2.weight", i + 1);

        weight_load(ctx, name.data(), block.se_conv2_w);

        (void)std::snprintf(name.data(), name.size(), "a.blk.%d.se_conv2.bias",
                            i + 1);

        weight_load(ctx, name.data(), block.se_conv2_b);
    }

    weight_load(ctx, "a.conv_out.weight", spk.conv_out_w);
    weight_load(ctx, "a.conv_out.bias", spk.conv_out_b);
    weight_load(ctx, "a.asp_tdnn.weight", spk.asp_tdnn_w);
    weight_load(ctx, "a.asp_tdnn.bias", spk.asp_tdnn_b);
    weight_load(ctx, "a.asp_attn.weight", spk.asp_attn_w);
    weight_load(ctx, "a.asp_attn.bias", spk.asp_attn_b);
    weight_load(ctx, "mm.a.fc.weight", spk.fc_w);
    weight_load(ctx, "mm.a.fc.bias", spk.fc_b);
}
} // namespace manotete::inference::tts
