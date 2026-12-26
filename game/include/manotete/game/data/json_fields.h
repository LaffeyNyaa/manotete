#ifndef MANOTETE_GAME_DATA_JSON_FIELDS_H
#define MANOTETE_GAME_DATA_JSON_FIELDS_H

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace manotete::game::data {
/// Stateless readers that interpret JSON values under the package format's type
/// and saturation rules, so every reader shares one contract.
class json_field_reader {
  public:
    using json = nlohmann::ordered_json;

    /// A JSON integer saturated to the int range: a value past either end, or
    /// an unsigned one past the sign bit, lands on the nearer bound.
    /// @param value JSON value to read.
    /// @return The saturated integer, or zero when the value is not an integer.
    /// @throws nlohmann::json::exception, std::bad_alloc on conversion or
    /// allocation failure.
    static int clamped_int(const json &value);

    /// A JSON integer saturated to one byte, with a negative one reading zero.
    /// @param value JSON value to read.
    /// @return The saturated byte, or zero when the value is not an integer.
    /// @throws nlohmann::json::exception, std::bad_alloc on conversion or
    /// allocation failure.
    static std::uint8_t clamped_byte(const json &value);

    /// Optional-strict readers: a missing key leaves `out` untouched and
    /// succeeds; a key of the wrong type fails.
    /// @param object JSON object to inspect.
    /// @param key Field name to look for.
    /// @param out Destination, written only when the key exists with the right
    /// type.
    /// @return True if the key is absent or has the requested type.
    /// @throws nlohmann::json::exception, std::bad_alloc on conversion or
    /// allocation failure.
    static bool read_string(const json &object, std::string_view key,
                            std::string &out);

    static bool read_integer(const json &object, std::string_view key,
                             std::int64_t &out);

    static bool read_int(const json &object, std::string_view key, int &out);

    /// Reads an integer field written as any JSON number, accepting the
    /// integer-valued floating numbers legacy documents may carry.
    /// @param object JSON object to inspect.
    /// @param key Field name to look for.
    /// @param out Destination, written only when the key exists as a number.
    /// @return True if the key is absent or is a number.
    /// @throws nlohmann::json::exception, std::bad_alloc on conversion or
    /// allocation failure.
    static bool read_numeric_int(const json &object, std::string_view key,
                                 int &out);

    static bool read_number(const json &object, std::string_view key,
                            float &out);

    static bool read_boolean(const json &object, std::string_view key,
                             bool &out);

    /// Reads a stored three-component vector, such as a scene position; a
    /// missing key leaves `out` untouched and succeeds, a short or non-numeric
    /// array fails.
    /// @param object JSON object to inspect.
    /// @param key Field name to look for.
    /// @param out Destination, written only when the array is well formed.
    /// @return True if the key is absent or carries three numbers.
    /// @throws nlohmann::json::exception, std::bad_alloc on conversion or
    /// allocation failure.
    static bool read_float_array(const json &object, std::string_view key,
                                 std::array<float, 3> &out);

    /// Appends the integer entries of a stored array, such as a scene's
    /// adjacency; a missing key leaves `out` untouched and succeeds, a
    /// non-array or a non-integer entry fails.
    /// @param object JSON object to inspect.
    /// @param key Field name to look for.
    /// @param out Destination the entries are appended to.
    /// @return True if the key is absent or carries only integers.
    /// @throws nlohmann::json::exception, std::bad_alloc on conversion or
    /// allocation failure.
    static bool read_int_array(const json &object, std::string_view key,
                               std::vector<int> &out);

    /// Required-field readers: a missing key is a format error, matching a
    /// manifest that must carry every field.
    /// @param object JSON object to inspect.
    /// @param key Field name that must be present.
    /// @param out Destination, written only when the key has the right type.
    /// @return True if the key is present with the requested type.
    /// @throws nlohmann::json::exception, std::bad_alloc on conversion or
    /// allocation failure.
    static bool required_string(const json &object, std::string_view key,
                                std::string &out);

    static bool required_integer(const json &object, std::string_view key,
                                 std::int64_t &out);

    static bool required_boolean(const json &object, std::string_view key,
                                 bool &out);

    /// Whether the object carries `key` with the requested type.
    /// @param object JSON object to inspect.
    /// @param key Field name to look for.
    /// @return True if the key exists with the requested type.
    static bool has_integer(const json &object, std::string_view key);

    static bool has_string(const json &object, std::string_view key);

    static bool has_boolean(const json &object, std::string_view key);

    /// Fallback readers: a missing or mistyped key yields `fallback`.
    /// @param value JSON value to read.
    /// @param fallback Value used when the field is absent or mistyped.
    /// @return The interpreted value, or `fallback`.
    /// @throws std::bad_alloc when a returned string needs allocation.
    static std::uint64_t unsigned_value(const json &value);

    /// @param object JSON object to inspect.
    /// @param key Field name to look for.
    /// @param fallback Value used when the field is absent or mistyped.
    /// @return The interpreted value, or `fallback`.
    static std::uint64_t unsigned_or(const json &object, std::string_view key,
                                     std::uint64_t fallback = 0);

    static std::int64_t integer_or(const json &object, std::string_view key,
                                   std::int64_t fallback = 0);

    static std::uint32_t uint32_or(const json &object, std::string_view key,
                                   std::uint32_t fallback = 0);

    static std::int32_t int32_or(const json &object, std::string_view key,
                                 std::int32_t fallback = 0);

    static std::uint16_t uint16_or(const json &object, std::string_view key,
                                   std::uint16_t fallback = 0);

    static std::uint8_t byte_value(const json &value,
                                   std::uint8_t fallback = 0);

    static std::uint8_t byte_or(const json &object, std::string_view key,
                                std::uint8_t fallback = 0);

    /// Whether the value is a boolean, or a number that is not zero: a journal
    /// wrote its flags as `0` and `1`, so both spellings mean the same here.
    /// @param value JSON value to read.
    /// @param fallback Value used when the value is neither boolean nor
    /// integer.
    /// @return The interpreted boolean, or `fallback`.
    static bool boolean_value(const json &value, bool fallback);

    static bool boolean_or(const json &object, std::string_view key,
                           bool fallback = false);

    /// @param object JSON object to inspect.
    /// @param key Field name to look for.
    /// @return The field's text, or an empty string when absent or mistyped.
    /// @throws std::bad_alloc when the returned string needs allocation.
    static std::string text_or(const json &object, std::string_view key);
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_JSON_FIELDS_H
