#ifndef MANOTETE_ENGINE_ONLINE_ONLINE_PROVIDERS_H
#define MANOTETE_ENGINE_ONLINE_ONLINE_PROVIDERS_H

#include <string_view>

namespace manotete::engine::online {
inline constexpr std::string_view deepseek_provider_id = "deepseek";

/** Provider id of the default online speech and translation vendor. */
inline constexpr std::string_view dashscope_provider_id =
    "dashscope-cn-beijing";

inline constexpr std::string_view fishaudio_provider_id = "fish-audio";

/** Provider id of the mainland TokenHub translation site. The international
    site uses another host and does not accept this site's API keys. */
inline constexpr std::string_view tokenhub_provider_id =
    "tokenhub-cn-guangzhou";

inline constexpr std::string_view dashscope_tts_model_id =
    "cosyvoice-v3.5-plus";

inline constexpr std::string_view dashscope_mt_model_id = "qwen-mt-plus";

inline constexpr std::string_view fishaudio_tts_model_id = "s3-pro";

/** Lightweight translation model of the TokenHub service. */
inline constexpr std::string_view tokenhub_mt_model_id = "hy-mt3-lite";
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_ONLINE_PROVIDERS_H
