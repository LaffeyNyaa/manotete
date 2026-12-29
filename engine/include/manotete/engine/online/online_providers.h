#ifndef MANO_ENGINE_ONLINE_ONLINE_PROVIDERS_H
#define MANO_ENGINE_ONLINE_ONLINE_PROVIDERS_H

/// Provider id of the default online speech and translation vendor.
#define MANO_DASHSCOPE_PROVIDER_ID "dashscope-cn-beijing"

/// Provider id of the Fish Audio speech vendor.
#define MANO_FISHAUDIO_PROVIDER_ID "fish-audio"

/// Provider id of the DeepSeek chat vendor.
#define MANO_DEEPSEEK_PROVIDER_ID "deepseek"

/// Provider id of the mainland TokenHub translation site. The international
/// site uses another host and does not accept this site's API keys.
#define MANO_TOKENHUB_PROVIDER_ID "tokenhub-cn-guangzhou"

#define MANO_DASHSCOPE_TTS_MODEL_ID "cosyvoice-v3.5-plus"
#define MANO_DASHSCOPE_MT_MODEL_ID "qwen-mt-plus"
#define MANO_FISHAUDIO_TTS_MODEL_ID "s3-pro"

/// Lightweight translation model of the TokenHub service.
#define MANO_TOKENHUB_MT_MODEL_ID "hy-mt3-lite"

/// Host of the DashScope site: speech synthesis, translation and voice
/// customization all post here under their own path, so the host is spelled
/// once and every service joins it through a named provider target.
#define MANO_DASHSCOPE_BASE_URL "https://maas.qianwenaiapi.com"

/// Path of the streaming speech synthesis service under the DashScope host.
#define MANO_DASHSCOPE_TTS_PATH "/api/v1/services/audio/tts/SpeechSynthesizer"

/// Path of the text generation service, which serves translation.
#define MANO_DASHSCOPE_TRANSLATION_PATH                                        \
    "/api/v1/services/aigc/text-generation/generation"

/// Path of the voice customization service: enrollment, listing and deletion.
#define MANO_DASHSCOPE_CUSTOMIZATION_PATH                                      \
    "/api/v1/services/audio/tts/customization"

/// Host of the Fish Audio speech vendor.
#define MANO_FISHAUDIO_BASE_URL "https://api.fish.audio"

/// Path of the native Fish speech synthesis service.
#define MANO_FISHAUDIO_TTS_PATH "/v1/tts"

/// Host of the mainland TokenHub site.
#define MANO_TOKENHUB_BASE_URL "https://tokenhub.tencentmaas.com"

/// Path of the dedicated TokenHub translation endpoint.
#define MANO_TOKENHUB_TRANSLATION_PATH "/v1/api/translations"

#endif // MANO_ENGINE_ONLINE_ONLINE_PROVIDERS_H
