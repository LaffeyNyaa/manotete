#include "mano/game/assets/online_voice.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mano/engine/online/dashscope.h"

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
}

TEST_CASE("the wav encoder clamps samples into the pcm range",
          "[online_voice]") {
    const float samples[] = {1.5f, -2.0f};

    const std::string bytes = encode_wav_pcm16(samples, 2, 24000, 1000);

    REQUIRE(bytes.size() == 44 + 2 * 2);
    REQUIRE(read_u16(bytes, 44) == 32767);
    REQUIRE(read_u16(bytes, 46) == static_cast<std::uint16_t>(-32767));
}

TEST_CASE("the wav encoder truncates long inputs", "[online_voice]") {
    std::vector<float> samples(5000, 0.25f);

    const std::string bytes =
        encode_wav_pcm16(samples.data(), samples.size(), 16000, 1000);

    REQUIRE(bytes.size() == 44 + 1000 * 2);
    REQUIRE(read_u32(bytes, 4) == 36 + 1000 * 2);
    REQUIRE(read_u32(bytes, 40) == 1000 * 2);
}

TEST_CASE("the wav encoder keeps an empty stream a valid header",
          "[online_voice]") {
    const std::string bytes = encode_wav_pcm16(nullptr, 0, 16000, 1000);

    REQUIRE(bytes.size() == 44);
    REQUIRE(read_u32(bytes, 4) == 36);
    REQUIRE(read_u32(bytes, 40) == 0);
}

TEST_CASE("resolve_api_key falls back to the provider environment variable",
          "[online_voice]") {
    constexpr const char *name = "DASHSCOPE_API_KEY";

    const char *previous = std::getenv(name);
    const bool had_previous = previous != nullptr;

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
        set_env_value(name, previous);
    }
}
