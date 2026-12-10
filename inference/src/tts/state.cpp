#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {

int prompt_prefix_rows(const float *speaker_embd) {
    return prompt_head_rows + (speaker_embd != nullptr ? 1 : 0);
}

} // namespace manotete::inference::tts
