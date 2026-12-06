#include "mano/game/assets/online_voice.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mano/engine/online/dashscope.h"
#include "mano/engine/online/fishaudio.h"

namespace {

using mano::engine::online::dashscope_provider_id;
using mano::engine::online::resolve_api_key;
using mano::game::assets::encode_wav_pcm16;

/** resolve_api_key reads the C runtime environment, so the test controls the
    same environment the production code sees. */
#if defined(_WIN32)
void set_env_value(const char *name, const char *value) {
    _putenv((std::string(name) + '=' + value).c_str());
}

void unset_env_value(const char *name) {
    _putenv((std::string(name) + '=').c_str());
}
#else
void set_env_value(const char *name, const char *value) {
    setenv(name, value, 1);
}

void unset_env_value(const char *name) { unsetenv(name); }
#endif

std::uint16_t read_u16(const std::string &bytes, std::size_t offset) {
    return static_cast<std::uint16_t>(
        static_cast<std::uint8_t>(bytes[offset]) |
        static_cast<std::uint16_t>(static_cast<std::uint8_t>(bytes[offset + 1])
                                   << 8));
}

std::uint32_t read_u32(const std::string &bytes, std::size_t offset) {
    return static_cast<std::uint32_t>(
               static_cast<std::uint8_t>(bytes[offset])) |
           (static_cast<std::uint32_t>(
                static_cast<std::uint8_t>(bytes[offset + 1]))
            << 8) |
           (static_cast<std::uint32_t>(
                static_cast<std::uint8_t>(bytes[offset + 2]))
            << 16) |
           (static_cast<std::uint32_t>(
                static_cast<std::uint8_t>(bytes[offset + 3]))
            << 24);
}

} // namespace

TEST_CASE("the wav encoder writes a mono 16-bit pcm header", "[online_voice]") {
    const float samples[] = {0.0f, 0.5f, -0.5f};

    const std::string bytes = encode_wav_pcm16(samples, 3, 16000, 1000);

    REQUIRE(bytes.size() == 44 + 3 * 2);
    REQUIRE(bytes.substr(0, 4) == "RIFF");
    REQUIRE(read_u32(bytes, 4) == 36 + 3 * 2);
    REQUIRE(bytes.substr(8, 4) == "WAVE");
    REQUIRE(bytes.substr(12, 4) == "fmt ");
    REQUIRE(read_u32(bytes, 16) == 16);
    REQUIRE(read_u16(bytes, 20) == 1);
    REQUIRE(read_u16(bytes, 22) == 1);
    REQUIRE(read_u32(bytes, 24) == 16000);
    REQUIRE(read_u32(bytes, 28) == 32000);
    REQUIRE(read_u16(bytes, 32) == 2);
    REQUIRE(read_u16(bytes, 34) == 16);
    REQUIRE(bytes.substr(36, 4) == "data");
    REQUIRE(read_u32(bytes, 40) == 3 * 2);
    REQUIRE(read_u16(bytes, 44) == 0);
    REQUIRE(read_u16(bytes, 46) == static_cast<std::uint16_t>(16383));
    REQUIRE(read_u16(bytes, 48) == static_cast<std::uint16_t>(-16383));

    const std::string empty = encode_wav_pcm16(nullptr, 0, 16000, 1000);

    REQUIRE(empty.size() == 44);
    REQUIRE(read_u32(empty, 4) == 36);
    REQUIRE(read_u32(empty, 40) == 0);

    const float clipped[] = {1.5f, -2.0f};

    const std::string clamped = encode_wav_pcm16(clipped, 2, 24000, 1000);

    REQUIRE(clamped.size() == 44 + 2 * 2);
    REQUIRE(read_u16(clamped, 44) == 32767);
    REQUIRE(read_u16(clamped, 46) == static_cast<std::uint16_t>(-32767));
}

TEST_CASE("the wav encoder truncates long inputs", "[online_voice]") {
    std::vector<float> samples(5000, 0.25f);

    const std::string bytes =
        encode_wav_pcm16(samples.data(), samples.size(), 16000, 1000);

    REQUIRE(bytes.size() == 44 + 1000 * 2);
    REQUIRE(read_u32(bytes, 4) == 36 + 1000 * 2);
    REQUIRE(read_u32(bytes, 40) == 1000 * 2);
}

TEST_CASE("resolve_api_key falls back to the provider environment variable",
          "[online_voice]") {
    constexpr const char *name = "DASHSCOPE_API_KEY";

    const char *previous = std::getenv(name);
    const bool had_previous = previous != nullptr;
    const std::string saved_previous = had_previous ? previous : "";

    set_env_value(name, "env-key");

    // The stored key wins over the environment variable, whatever the
    // provider is.
    REQUIRE(resolve_api_key({}, "field-key") == "field-key");

    REQUIRE(resolve_api_key(std::string(dashscope_provider_id), "field-key") ==
            "field-key");

    REQUIRE(resolve_api_key("other-provider", "field-key") == "field-key");

    // An empty stored key falls back to the environment variable. An empty
    // provider counts as the only supported vendor, so the variable still
    // applies; an unknown provider has no variable to consult.
    REQUIRE(resolve_api_key({}, {}) == "env-key");
    REQUIRE(resolve_api_key(std::string(dashscope_provider_id), {}) ==
            "env-key");
    REQUIRE(resolve_api_key("other-provider", {}) == "");

    // With neither the stored key nor the environment variable the key is
    // incomplete.
    unset_env_value(name);
    REQUIRE(resolve_api_key({}, {}) == "");

    if (had_previous) {
        set_env_value(name, saved_previous.c_str());
    }
}

TEST_CASE("every offered online speech model accepts a tone prompt",
          "[online_voice]") {
    using mano::game::assets::tts_supports_tone;

    REQUIRE_FALSE(tts_supports_tone(false, {}, {}));

    for (const std::string_view model :
         mano::engine::online::dashscope_tts_model_ids) {
        REQUIRE(tts_supports_tone(true, {}, model));

        REQUIRE(tts_supports_tone(
            true, mano::engine::online::dashscope_provider_id, model));
    }

    for (const std::string_view model :
         mano::engine::online::fishaudio_tts_model_ids) {
        REQUIRE(tts_supports_tone(
            true, mano::engine::online::fishaudio_provider_id, model));

        REQUIRE_FALSE(tts_supports_tone(true, {}, model));
    }

    /** The local model has no instruction channel, and a stale or unknown
        model must hide the control instead of receiving a prompt the service
        might reject. */
    REQUIRE_FALSE(tts_supports_tone(true, {}, "qwen3-tts-0.6B-Base"));

    REQUIRE_FALSE(tts_supports_tone(true, "other-provider", "s3-pro"));

    REQUIRE_FALSE(tts_supports_tone(
        true, mano::engine::online::dashscope_provider_id, "unknown-model"));
}

TEST_CASE(
    "Fish resolves its own API key without borrowing another provider's key",
    "[online_voice]") {
    constexpr const char *name = "FISH_API_KEY";
    const char *previous = std::getenv(name);
    const bool had_previous = previous != nullptr;
    const std::string saved = had_previous ? previous : "";
    set_env_value(name, "fish-env-key");
    const std::string fallback = resolve_api_key("fish-audio", "");

    const std::string configured =
        resolve_api_key("fish-audio", "fish-field-key");

    unset_env_value(name);
    const std::string absent = resolve_api_key("fish-audio", "");

    if (had_previous) {
        set_env_value(name, saved.c_str());
    }

    REQUIRE(fallback == "fish-env-key");
    REQUIRE(configured == "fish-field-key");
    REQUIRE(absent.empty());
}
