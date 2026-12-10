#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

#include "manotete/inference/cancel.h"
#include "manotete/inference/log.h"
#include "manotete/inference/tts/model_loading.h"
#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {
namespace {

constexpr std::size_t vocab_cancel_stride = 8192;

int special_token(const backbone &bb, const char *piece, std::int32_t &out) {
    const std::uint32_t vocab = bb.tokenizer->vocab_size();

    for (std::uint32_t id = 0; id < vocab; ++id) {
        if (id % vocab_cancel_stride == 0) {
            check_cancelled();
        }

        if (bb.tokenizer->token_text(id) == piece) {
            out = static_cast<std::int32_t>(id);
            return 0;
        }
    }

    return -1;
}

} // namespace

void mmproj_load(const backbone &bb, predictor &pred, decoder &weights,
                 speaker_encoder &spk, token_map &tokens, const char *path) {
    log_record(manotete_log_level::Info, manotete_log_stage::MmprojParsing,
               path);

    model::gguf ctx(path);
    check_cancelled();
    pred.n_layer = 5;
    pred.n_embd = bb.n_embd;
    pred.n_head = 16;
    pred.n_head_kv = 8;
    pred.head_dim = 128;
    pred.n_ff = bb.n_ff;
    pred.n_code_vocab = 2048;
    pred.eps = 1e-6F;
    pred.rope_base = 1000000.0F;
    predictor_load(pred, ctx);

    log_record(manotete_log_level::Info,
               manotete_log_stage::PredictorWeightsLoaded);

    weights.transformer_n_layer = 8;
    weights.transformer_n_embd = 512;
    weights.transformer_n_head = 16;
    weights.transformer_n_head_kv = 16;
    weights.transformer_head_dim = 64;
    weights.transformer_ffn = 1024;
    weights.transformer_swa = 72;
    weights.transformer_eps = 1e-5F;
    weights.transformer_rope_base = 10000.0F;
    weights.up_n_block = 2;
    weights.dac_n_block = 4;
    weights.dac_n_res = 3;
    weights.dac_out_channels[0] = 768;
    weights.dac_out_channels[1] = 384;
    weights.dac_out_channels[2] = 192;
    weights.dac_out_channels[3] = 96;
    weights.dac_strides[0] = 8;
    weights.dac_strides[1] = 5;
    weights.dac_strides[2] = 4;
    weights.dac_strides[3] = 3;
    weights.dac_kernels[0] = 16;
    weights.dac_kernels[1] = 10;
    weights.dac_kernels[2] = 8;
    weights.dac_kernels[3] = 6;
    weights.dac_in_channels = 1024;
    decoder_load(weights, ctx);

    log_record(manotete_log_level::Info,
               manotete_log_stage::DecoderWeightsLoaded);

    speaker_encoder_load(spk, ctx);

    log_record(manotete_log_level::Info,
               manotete_log_stage::EncoderWeightsLoaded);

    check_cancelled();

    static constexpr const char *pieces[] = {
        "<|codec_0|>",
        "<|codec_bos|>",
        "<|codec_eos_token|>",
        "<|codec_pad|>",
        "<|codec_think|>",
        "<|codec_think_bos|>",
        "<|codec_think_eos|>",
        "<tts_pad>",
        "<tts_text_bos>",
        "<tts_text_eod>",
        "<|codec_language_chinese|>",
        "<|codec_language_english|>",
        "<|codec_language_french|>",
        "<|codec_language_german|>",
        "<|codec_language_italian|>",
        "<|codec_language_japanese|>",
        "<|codec_language_korean|>",
        "<|codec_language_portuguese|>",
        "<|codec_language_russian|>",
        "<|codec_language_spanish|>",
    };

    std::int32_t *const slots[] = {
        &tokens.codec_0,         &tokens.codec_bos,    &tokens.codec_eos,
        &tokens.codec_pad,       &tokens.codec_think,  &tokens.codec_think_bos,
        &tokens.codec_think_eos, &tokens.tts_pad,      &tokens.tts_bos,
        &tokens.tts_eos,         &tokens.lang_chinese, &tokens.lang_english,
        &tokens.lang_french,     &tokens.lang_german,  &tokens.lang_italian,
        &tokens.lang_japanese,   &tokens.lang_korean,  &tokens.lang_portuguese,
        &tokens.lang_russian,    &tokens.lang_spanish,
    };

    for (std::size_t i = 0; i < sizeof(pieces) / sizeof(pieces[0]); ++i) {
        if (special_token(bb, pieces[i], *slots[i]) != 0) {
            throw std::runtime_error(std::string("missing special token ") +
                                     pieces[i]);
        }
    }
}

} // namespace manotete::inference::tts
