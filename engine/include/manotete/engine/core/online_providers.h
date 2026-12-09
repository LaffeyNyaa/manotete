#pragma once

#include <string_view>

namespace manotete::engine::core {

/** Provider id of the DeepSeek chat-completion service. */
inline constexpr std::string_view deepseek_provider_id = "deepseek";

/** Provider id of the default online speech and translation vendor. */
inline constexpr std::string_view dashscope_provider_id =
    "dashscope-cn-beijing";

/** Provider id of the Fish speech service. */
inline constexpr std::string_view fishaudio_provider_id = "fish-audio";

/** Provider id of the mainland TokenHub translation site. The international
    site uses another host and does not accept this site's API keys. */
inline constexpr std::string_view tokenhub_provider_id =
    "tokenhub-cn-guangzhou";

/** Default model of the online speech service. */
inline constexpr std::string_view dashscope_tts_model_id =
    "cosyvoice-v3.5-plus";

/** Model of the online translation service. */
inline constexpr std::string_view dashscope_mt_model_id = "qwen-mt-plus";

/** Default model of the Fish speech service. */
inline constexpr std::string_view fishaudio_tts_model_id = "s3-pro";

/** Lightweight translation model of the TokenHub service. */
inline constexpr std::string_view tokenhub_mt_model_id = "hy-mt3-lite";

} // namespace manotete::engine::core
