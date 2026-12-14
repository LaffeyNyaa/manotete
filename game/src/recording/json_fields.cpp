#include "manotete/game/recording/json_fields.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

namespace manotete::game::recording::json_fields {
int clamped_int(const json &value) {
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

std::uint8_t clamped_byte(const json &value) {
    if (!value.is_number_integer()) {
        return 0;
    }

    const std::int64_t number =
        value.is_number_unsigned()
            ? static_cast<std::int64_t>(value.get<std::uint64_t>())
            : value.get<std::int64_t>();

    return static_cast<std::uint8_t>(std::clamp<std::int64_t>(number, 0, 255));
}

bool read_string(const json &object, std::string_view key, std::string &out) {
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

bool read_integer(const json &object, std::string_view key, std::int64_t &out) {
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

bool read_int(const json &object, std::string_view key, int &out) {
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

bool read_number(const json &object, std::string_view key, float &out) {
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

bool read_boolean(const json &object, std::string_view key, bool &out) {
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

bool required_string(const json &object, std::string_view key,
                     std::string &out) {
    return object.contains(key) && read_string(object, key, out);
}

bool required_integer(const json &object, std::string_view key,
                      std::int64_t &out) {
    return object.contains(key) && read_integer(object, key, out);
}

bool required_boolean(const json &object, std::string_view key, bool &out) {
    return object.contains(key) && read_boolean(object, key, out);
}

bool has_integer(const json &object, std::string_view key) {
    const auto value = object.find(key);
    return value != object.end() && value->is_number_integer();
}

bool has_string(const json &object, std::string_view key) {
    const auto value = object.find(key);
    return value != object.end() && value->is_string();
}

bool has_boolean(const json &object, std::string_view key) {
    const auto value = object.find(key);

    return value != object.end() &&
           (value->is_boolean() || value->is_number_integer());
}

std::uint64_t unsigned_value(const json &value) {
    if (!value.is_number_integer()) {
        return 0;
    }

    if (value.is_number_unsigned()) {
        return value.get<std::uint64_t>();
    }

    const std::int64_t number = value.get<std::int64_t>();
    return number < 0 ? 0 : static_cast<std::uint64_t>(number);
}

std::uint64_t unsigned_or(const json &object, std::string_view key,
                          std::uint64_t fallback) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : unsigned_value(*value);
}

std::int64_t integer_or(const json &object, std::string_view key,
                        std::int64_t fallback) {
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

std::uint32_t uint32_or(const json &object, std::string_view key,
                        std::uint32_t fallback) {
    return static_cast<std::uint32_t>(
        std::min<std::uint64_t>(unsigned_or(object, key, fallback),
                                std::numeric_limits<std::uint32_t>::max()));
}

std::int32_t int32_or(const json &object, std::string_view key,
                      std::int32_t fallback) {
    return static_cast<std::int32_t>(
        std::clamp<std::int64_t>(integer_or(object, key, fallback),
                                 std::numeric_limits<std::int32_t>::min(),
                                 std::numeric_limits<std::int32_t>::max()));
}

std::uint16_t uint16_or(const json &object, std::string_view key,
                        std::uint16_t fallback) {
    return static_cast<std::uint16_t>(
        std::min<std::uint64_t>(unsigned_or(object, key, fallback),
                                std::numeric_limits<std::uint16_t>::max()));
}

std::uint8_t byte_value(const json &value, std::uint8_t fallback) {
    if (!value.is_number_integer()) {
        return fallback;
    }

    return static_cast<std::uint8_t>(std::min<std::uint64_t>(
        unsigned_value(value), std::numeric_limits<std::uint8_t>::max()));
}

std::uint8_t byte_or(const json &object, std::string_view key,
                     std::uint8_t fallback) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : byte_value(*value, fallback);
}

bool boolean_value(const json &value, bool fallback) {
    if (value.is_boolean()) {
        return value.get<bool>();
    }

    if (value.is_number_integer()) {
        return unsigned_value(value) != 0;
    }

    return fallback;
}

bool boolean_or(const json &object, std::string_view key, bool fallback) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : boolean_value(*value, fallback);
}

std::string text_or(const json &object, std::string_view key) {
    const auto value = object.find(key);

    if (value == object.end() || !value->is_string()) {
        return {};
    }

    return value->get<std::string>();
}
} // namespace manotete::game::recording::json_fields
