#ifndef MANOTETE_GAME_RECORDING_JSON_FIELDS_H
#define MANOTETE_GAME_RECORDING_JSON_FIELDS_H

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace manotete::game::recording::json_fields {
using json = nlohmann::ordered_json;

/// A JSON integer saturated to the int range: a value past either end, or an
/// unsigned one past the sign bit, lands on the nearer bound.
int clamped_int(const json &value);

/// A JSON integer saturated to one byte, with a negative one reading zero.
std::uint8_t clamped_byte(const json &value);

/// Optional-strict readers: a missing key leaves `out` untouched and succeeds;
/// a key of the wrong type fails.
bool read_string(const json &object, std::string_view key, std::string &out);

bool read_integer(const json &object, std::string_view key, std::int64_t &out);

bool read_int(const json &object, std::string_view key, int &out);

bool read_number(const json &object, std::string_view key, float &out);

bool read_boolean(const json &object, std::string_view key, bool &out);

/// Required-field readers: a missing key is a format error, matching a manifest
/// that must carry every field.
bool required_string(const json &object, std::string_view key,
                     std::string &out);

bool required_integer(const json &object, std::string_view key,
                      std::int64_t &out);

bool required_boolean(const json &object, std::string_view key, bool &out);

/// Whether the object carries `key` with the requested type.
bool has_integer(const json &object, std::string_view key);

bool has_string(const json &object, std::string_view key);

bool has_boolean(const json &object, std::string_view key);

/// Fallback readers: a missing or mistyped key yields `fallback`.
std::uint64_t unsigned_value(const json &value);

std::uint64_t unsigned_or(const json &object, std::string_view key,
                          std::uint64_t fallback = 0);

std::int64_t integer_or(const json &object, std::string_view key,
                        std::int64_t fallback = 0);

std::uint32_t uint32_or(const json &object, std::string_view key,
                        std::uint32_t fallback = 0);

std::int32_t int32_or(const json &object, std::string_view key,
                      std::int32_t fallback = 0);

std::uint16_t uint16_or(const json &object, std::string_view key,
                        std::uint16_t fallback = 0);

std::uint8_t byte_value(const json &value, std::uint8_t fallback = 0);

std::uint8_t byte_or(const json &object, std::string_view key,
                     std::uint8_t fallback = 0);

/// Whether the value is a boolean, or a number that is not zero: a journal
/// wrote its flags as `0` and `1`, so both spellings mean the same here.
bool boolean_value(const json &value, bool fallback);

bool boolean_or(const json &object, std::string_view key,
                bool fallback = false);

std::string text_or(const json &object, std::string_view key);
} // namespace manotete::game::recording::json_fields

#endif // MANOTETE_GAME_RECORDING_JSON_FIELDS_H
