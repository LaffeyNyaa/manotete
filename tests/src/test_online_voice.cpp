#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/platform/env.h"
#include "manotete/game/assets/online_voice.h"

namespace {
namespace online = manotete::engine::online;

using manotete::engine::platform::read_env;
using manotete::game::assets::encode_wav_pcm16;
using manotete::game::assets::tts_supports_tone;

#ifdef _WIN32
void put_env_value(std::string_view name, std::string_view value) {
    _putenv((std::string(name) + '=' + std::string(value)).c_str());
}

void unset_env_value(std::string_view name) {
    _putenv((std::string(name) + '=').c_str());
}
#else
void put_env_value(std::string_view name, std::string_view value) {
    setenv(std::string(name).c_str(), std::string(value).c_str(), 1);
}

void unset_env_value(std::string_view name) {
    unsetenv(std::string(name).c_str());
}
#endif

/// Sets or clears one environment variable for a scope and restores whatever
/// the process held before, so no case leaks its key into another.
struct scoped_env {
    std::string name;
    std::optional<std::string> previous;

    scoped_env(std::string_view key, std::optional<std::string_view> value)
        : name(key), previous(read_env(key)) {
        if (value) {
            put_env_value(name, *value);
        } else {
            unset_env_value(name);
        }
    }

    ~scoped_env() {
        try {
            if (previous) {
                put_env_value(name, *previous);
            } else {
                unset_env_value(name);
            }
        } catch (...) {
            [[maybe_unused]] const std::exception_ptr ignored =
                std::current_exception();
        }
    }

    scoped_env(const scoped_env &) = delete;
    scoped_env &operator=(const scoped_env &) = delete;
    scoped_env(scoped_env &&) = delete;
    scoped_env &operator=(scoped_env &&) = delete;
};

/// One little-endian integer field of the wav header: where it starts and how
/// wide it is. Bundled so an offset cannot land in the width's slot.
struct uint_field {
    std::size_t offset = 0;
    int width = 0;
};

std::uint32_t read_uint(const std::string &bytes, const uint_field &field) {
    std::uint32_t value = 0;

    for (int index = 0; index < field.width; ++index) {
        value |= static_cast<std::uint32_t>(
                     static_cast<std::uint8_t>(bytes.at(field.offset + index)))
                 << static_cast<unsigned>(8 * index);
    }

    return value;
}
} // namespace

TEST_CASE("wav encoding, key resolution and tone support", "[online_voice]") {
    SECTION("the wav encoder writes a mono 16-bit pcm header and clamps") {
        const std::array samples = {0.0F, 0.5F, -0.5F};

        const std::string bytes = encode_wav_pcm16(
            samples, {.sample_rate = 16000, .max_samples = 1000});

        REQUIRE(bytes.size() == 44 + 6);
        REQUIRE(bytes.substr(0, 4) == "RIFF");
        REQUIRE(read_uint(bytes, {24, 4}) == 16000);
        REQUIRE(read_uint(bytes, {46, 2}) == 16383);

        const std::array clipped = {1.5F, -2.0F};

        const std::string clamp = encode_wav_pcm16(
            clipped, {.sample_rate = 24000, .max_samples = 1000});

        REQUIRE(read_uint(clamp, {44, 2}) == 32767);

        const std::vector<float> many(5000, 0.25F);

        const std::string truncated =
            encode_wav_pcm16(many, {.sample_rate = 16000, .max_samples = 1000});

        REQUIRE(read_uint(truncated, {40, 4}) == 2000);
        REQUIRE(encode_wav_pcm16({}, {16000, 1000}).size() == 44);
    }

    SECTION("resolve_api_key falls back to the environment") {
        constexpr std::string_view name = "DASHSCOPE_API_KEY";

        {
            const scoped_env env(name, "env-key");

            REQUIRE(online::resolve_api_key({{}, "field-key"}) == "field-key");
            REQUIRE(online::resolve_api_key({{}, {}}) == "env-key");
            REQUIRE(online::resolve_api_key({"other-provider", {}}).empty());
        }

        {
            const scoped_env env(name, std::nullopt);
            REQUIRE(online::resolve_api_key({{}, {}}).empty());
        }
    }

    SECTION("providers keep their own key and only some models take a tone") {
        constexpr std::string_view name = "FISH_API_KEY";

        {
            const scoped_env env(name, "fish-env-key");

            REQUIRE(online::resolve_api_key({"fish-audio", ""}) ==
                    "fish-env-key");

            REQUIRE(online::resolve_api_key({"fish-audio", "field"}) ==
                    "field");
        }

        for (const std::string_view model : online::dashscope_tts_model_ids) {
            REQUIRE(tts_supports_tone({{}, model}));
        }

        for (const std::string_view model : online::fishaudio_tts_model_ids) {
            REQUIRE(tts_supports_tone({online::fishaudio_provider_id, model}));
        }

        REQUIRE_FALSE(tts_supports_tone({{}, "unlisted-model"}));
    }
}
