#include "manotete/inference/tts/synthesizer_state.h"

#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {

runtime execution(synthesizer_state &state) {
    return runtime{&state.arena, state.gpu, &state.host, &state.prefix};
}

void reset_generation(synthesizer_state &state, runtime &run) {
    predictor_reset(state.predictor, run);
    code2wav_reset(state.waveform, state.waveform_state, run);
}

} // namespace manotete::inference::tts
