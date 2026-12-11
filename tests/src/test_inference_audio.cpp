#include <cstdint>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/inference/tts/state.h"

namespace {
using manotete::inference::tts::audio_free;
using manotete::inference::tts::audio_load;

void append_u16(std::vector<unsigned char> &bytes, std::uint16_t value) {
    // widen to unsigned first: uint16 promotes to signed int in bitwise ops
    const unsigned raw = value;

    bytes.push_back(static_cast<unsigned char>(raw & 0xFFU));
    bytes.push_back(static_cast<unsigned char>((raw >> 8u) & 0xFFU));
}

void append_u32(std::vector<unsigned char> &bytes, std::uint32_t value) {
    for (unsigned shift = 0U; shift < 32U; shift += 8U) {
        bytes.push_back(static_cast<unsigned char>((value >> shift) & 0xFFU));
    }
}

void append_tag(std::vector<unsigned char> &bytes, const char *tag) {
    bytes.insert(bytes.end(), tag, tag + 4);
}

std::vector<unsigned char> wav_start(std::uint32_t data_bytes) {
    std::vector<unsigned char> bytes;
    append_tag(bytes, "RIFF");
    append_u32(bytes, 36 + data_bytes);
    append_tag(bytes, "WAVE");
    return bytes;
}

void append_fmt(std::vector<unsigned char> &bytes, std::uint32_t sample_rate) {
    append_tag(bytes, "fmt ");
    append_u32(bytes, 16);
    append_u16(bytes, 1);
    append_u16(bytes, 1);
    append_u32(bytes, sample_rate);
    append_u32(bytes, sample_rate * 2);
    append_u16(bytes, 2);
    append_u16(bytes, 16);
}
} // namespace

TEST_CASE("audio_load decodes a mono 16-bit wav and rejects a torn one",
          "[inference][audio]") {
    SECTION("mono 16-bit samples decode") {
        const std::int16_t samples[] = {0, 16384, -16384, 32767};
        const auto data_bytes = static_cast<std::uint32_t>(sizeof(samples));
        std::vector<unsigned char> bytes = wav_start(data_bytes);
        append_fmt(bytes, 24000);
        append_tag(bytes, "data");
        append_u32(bytes, data_bytes);

        for (std::int16_t sample : samples) {
            append_u16(bytes, static_cast<std::uint16_t>(sample));
        }

        float *out = nullptr;
        int count = 0;
        REQUIRE(audio_load(bytes.data(), bytes.size(), &out, &count) == 0);
        REQUIRE(count == 4);
        REQUIRE(out != nullptr);
        REQUIRE(out[1] == Catch::Approx(0.5F));
        REQUIRE(out[2] == Catch::Approx(-0.5F));
        REQUIRE(out[3] == Catch::Approx(32767.0F / 32768.0F));
        audio_free(out);
    }

    SECTION("a fmt chunk that overruns the buffer is rejected") {
        std::vector<unsigned char> bytes = wav_start(0);
        append_tag(bytes, "JUNK");
        append_u32(bytes, 8);
        bytes.insert(bytes.end(), 8, 0);
        append_tag(bytes, "fmt ");
        append_u32(bytes, 16);
        append_u16(bytes, 1);
        append_u16(bytes, 1);
        append_u32(bytes, 24000);

        float *out = nullptr;
        int count = 0;
        REQUIRE(audio_load(bytes.data(), bytes.size(), &out, &count) == -1);
        REQUIRE(out == nullptr);
        REQUIRE(count == 0);
    }
}
