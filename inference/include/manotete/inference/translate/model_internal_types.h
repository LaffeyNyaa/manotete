#ifndef MANOTETE_INFERENCE_SRC_TRANSLATE_MODEL_INTERNAL_TYPES_H
#define MANOTETE_INFERENCE_SRC_TRANSLATE_MODEL_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::inference::translate {
/// One turn handed to the chat template, holding both strings as views so a
/// message never copies the prompt it renders.
struct message {
    std::string_view role;
    std::string_view content;
};
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_SRC_TRANSLATE_MODEL_INTERNAL_TYPES_H
