#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace manotete::game::recording::json_fields {

using json = nlohmann::ordered_json;

/** A JSON integer clamped to int, with the same out-of-range folding the
    character and definition files have always used. */
inline int clamped_int(const json &value) {
    if (!value.is_number_integer()) {
        return 0;
    }

    const std::int64_t number =
        value.is_number_unsigned()
            ? static_cast<std::int64_t>(value.get<std::uint64_t>())
            : value.get<std::int64_t>();

    if (number < std::numeric_limits<int>::min()) {
        return std::numeric_limits<int>::min();
    }

    if (number > std::numeric_limits<int>::max()) {
        return std::numeric_limits<int>::max();
    }

    return static_cast<int>(number);
}

/** A JSON integer clamped to one byte. */
inline std::uint8_t clamped_byte(const json &value) {
    if (!value.is_number_integer()) {
        return 0;
    }

    const std::int64_t number =
        value.is_number_unsigned()
            ? static_cast<std::int64_t>(value.get<std::uint64_t>())
            : value.get<std::int64_t>();

    return static_cast<std::uint8_t>(std::clamp<std::int64_t>(number, 0, 255));
}

/** Optional-strict readers: a missing key leaves `out` untouched and succeeds;
    a key of the wrong type fails. */
inline bool read_string(const json &object, const char *key, std::string &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_string()) {
        return false;
    }

    out = value->get<std::string>();
    return true;
}

inline bool read_integer(const json &object, const char *key,
                         std::int64_t &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_number_integer()) {
        return false;
    }

    out = value->is_number_unsigned()
              ? static_cast<std::int64_t>(value->get<std::uint64_t>())
              : value->get<std::int64_t>();

    return true;
}

inline bool read_int(const json &object, const char *key, int &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_number_integer()) {
        return false;
    }

    out = clamped_int(*value);
    return true;
}

inline bool read_number(const json &object, const char *key, float &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_number()) {
        return false;
    }

    out = static_cast<float>(value->get<double>());
    return true;
}

inline bool read_boolean(const json &object, const char *key, bool &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_boolean()) {
        return false;
    }

    out = value->get<bool>();
    return true;
}

/** Required-field readers: a missing key is a format error, matching a manifest
    that must carry every field. */
inline bool required_string(const json &object, const char *key,
                            std::string &out) {
    return object.find(key) != object.end() && read_string(object, key, out);
}

inline bool required_integer(const json &object, const char *key,
                             std::int64_t &out) {
    return object.find(key) != object.end() && read_integer(object, key, out);
}

inline bool required_boolean(const json &object, const char *key, bool &out) {
    return object.find(key) != object.end() && read_boolean(object, key, out);
}

/** Whether the object carries `key` with the requested type. */
inline bool has_integer(const json &object, const char *key) {
    const auto value = object.find(key);
    return value != object.end() && value->is_number_integer();
}

inline bool has_string(const json &object, const char *key) {
    const auto value = object.find(key);
    return value != object.end() && value->is_string();
}

inline bool has_boolean(const json &object, const char *key) {
    const auto value = object.find(key);

    return value != object.end() &&
           (value->is_boolean() || value->is_number_integer());
}

/** Fallback readers: a missing or mistyped key yields `fallback`. */
inline std::uint64_t unsigned_value(const json &value) {
    if (!value.is_number_integer()) {
        return 0;
    }

    if (value.is_number_unsigned()) {
        return value.get<std::uint64_t>();
    }

    const std::int64_t number = value.get<std::int64_t>();
    return number < 0 ? 0 : static_cast<std::uint64_t>(number);
}

inline std::uint64_t unsigned_or(const json &object, const char *key,
                                 std::uint64_t fallback = 0) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : unsigned_value(*value);
}

inline std::int64_t integer_or(const json &object, const char *key,
                               std::int64_t fallback = 0) {
    const auto value = object.find(key);

    if (value == object.end() || !value->is_number_integer()) {
        return fallback;
    }

    if (value->is_number_unsigned()) {
        const std::uint64_t number = value->get<std::uint64_t>();

        const auto maximum = static_cast<std::uint64_t>(
            std::numeric_limits<std::int64_t>::max());

        return number > maximum ? std::numeric_limits<std::int64_t>::max()
                                : static_cast<std::int64_t>(number);
    }

    return value->get<std::int64_t>();
}

inline std::uint32_t uint32_or(const json &object, const char *key,
                               std::uint32_t fallback = 0) {
    return static_cast<std::uint32_t>(
        std::min<std::uint64_t>(unsigned_or(object, key, fallback),
                                std::numeric_limits<std::uint32_t>::max()));
}

inline std::int32_t int32_or(const json &object, const char *key,
                             std::int32_t fallback = 0) {
    return static_cast<std::int32_t>(
        std::clamp<std::int64_t>(integer_or(object, key, fallback),
                                 std::numeric_limits<std::int32_t>::min(),
                                 std::numeric_limits<std::int32_t>::max()));
}

inline std::uint16_t uint16_or(const json &object, const char *key,
                               std::uint16_t fallback = 0) {
    return static_cast<std::uint16_t>(
        std::min<std::uint64_t>(unsigned_or(object, key, fallback),
                                std::numeric_limits<std::uint16_t>::max()));
}

inline std::uint8_t byte_value(const json &value, std::uint8_t fallback = 0) {
    if (!value.is_number_integer()) {
        return fallback;
    }

    return static_cast<std::uint8_t>(std::min<std::uint64_t>(
        unsigned_value(value), std::numeric_limits<std::uint8_t>::max()));
}

inline std::uint8_t byte_or(const json &object, const char *key,
                            std::uint8_t fallback = 0) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : byte_value(*value, fallback);
}

inline bool boolean_value(const json &value, bool fallback) {
    if (value.is_boolean()) {
        return value.get<bool>();
    }

    if (value.is_number_integer()) {
        return unsigned_value(value) != 0;
    }

    return fallback;
}

inline bool boolean_or(const json &object, const char *key,
                       bool fallback = false) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : boolean_value(*value, fallback);
}

inline std::string text_or(const json &object, const char *key,
                           std::string_view fallback = {}) {
    const auto value = object.find(key);

    if (value == object.end() || !value->is_string()) {
        return std::string{fallback};
    }

    return value->get<std::string>();
}

} // namespace manotete::game::recording::json_fields
