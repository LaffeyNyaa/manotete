#include "manotete/game/data/json_fields.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::game::data {
using json = json_field_reader::json;

namespace {
/// The integer as a wide signed value, saturating rather than folding an
/// unsigned number past the sign bit into a negative one.
/// @param value Value read from the parsed structure without taking ownership.
/// @param fallback Value used when the stored key is missing or invalid.
/// @return Computed count or index.
std::int64_t signed_value(const json &value, std::int64_t fallback) {
    if (!value.is_number_integer()) {
        return fallback;
    }

    if (!value.is_number_unsigned()) {
        return value.get<std::int64_t>();
    }

    const std::uint64_t number = value.get<std::uint64_t>();

    const auto ceiling =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());

    return number > ceiling ? std::numeric_limits<std::int64_t>::max()
                            : static_cast<std::int64_t>(number);
}
} // namespace

int json_field_reader::clamped_int(const json &value) {
    return static_cast<int>(
        std::clamp(signed_value(value, 0),
                   static_cast<std::int64_t>(std::numeric_limits<int>::min()),
                   static_cast<std::int64_t>(std::numeric_limits<int>::max())));
}

std::uint8_t json_field_reader::clamped_byte(const json &value) {
    return static_cast<std::uint8_t>(
        std::clamp(signed_value(value, 0), std::int64_t{0}, std::int64_t{255}));
}

bool json_field_reader::read_string(const json &object, std::string_view key,
                                    std::string &out) {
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

bool json_field_reader::read_integer(const json &object, std::string_view key,
                                     std::int64_t &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_number_integer()) {
        return false;
    }

    out = signed_value(*value, 0);
    return true;
}

bool json_field_reader::read_int(const json &object, std::string_view key,
                                 int &out) {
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

bool json_field_reader::read_numeric_int(const json &object,
                                         std::string_view key, int &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (value->is_number_integer()) {
        out = clamped_int(*value);
        return true;
    }

    if (!value->is_number_float()) {
        return false;
    }

    const double number = value->get<double>();

    if (number >= static_cast<double>(std::numeric_limits<int>::max())) {
        out = std::numeric_limits<int>::max();
    } else if (number <= static_cast<double>(std::numeric_limits<int>::min())) {
        out = std::numeric_limits<int>::min();
    } else {
        out = static_cast<int>(number);
    }

    return true;
}

bool json_field_reader::read_number(const json &object, std::string_view key,
                                    float &out) {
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

bool json_field_reader::read_boolean(const json &object, std::string_view key,
                                     bool &out) {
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

bool json_field_reader::read_float_array(const json &object,
                                         std::string_view key,
                                         std::array<float, 3> &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_array() || value->size() < out.size()) {
        return false;
    }

    for (std::size_t index = 0; index < out.size(); ++index) {
        if (!(*value).at(index).is_number()) {
            return false;
        }

        out.at(index) = static_cast<float>((*value).at(index).get<double>());
    }

    return true;
}

bool json_field_reader::read_int_array(const json &object, std::string_view key,
                                       std::vector<int> &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_array()) {
        return false;
    }

    out.reserve(value->size());

    for (const json &item : *value) {
        if (!item.is_number_integer()) {
            return false;
        }

        out.push_back(json_field_reader::clamped_int(item));
    }

    return true;
}

bool json_field_reader::required_string(const json &object,
                                        std::string_view key,
                                        std::string &out) {
    return object.contains(key) && read_string(object, key, out);
}

bool json_field_reader::required_integer(const json &object,
                                         std::string_view key,
                                         std::int64_t &out) {
    return object.contains(key) && read_integer(object, key, out);
}

bool json_field_reader::required_boolean(const json &object,
                                         std::string_view key, bool &out) {
    return object.contains(key) && read_boolean(object, key, out);
}

bool json_field_reader::has_integer(const json &object, std::string_view key) {
    const auto value = object.find(key);
    return value != object.end() && value->is_number_integer();
}

bool json_field_reader::has_string(const json &object, std::string_view key) {
    const auto value = object.find(key);
    return value != object.end() && value->is_string();
}

bool json_field_reader::has_boolean(const json &object, std::string_view key) {
    const auto value = object.find(key);

    return value != object.end() &&
           (value->is_boolean() || value->is_number_integer());
}

std::uint64_t json_field_reader::unsigned_value(const json &value) {
    if (!value.is_number_integer()) {
        return 0;
    }

    if (value.is_number_unsigned()) {
        return value.get<std::uint64_t>();
    }

    const std::int64_t number = value.get<std::int64_t>();
    return number < 0 ? 0 : static_cast<std::uint64_t>(number);
}

std::uint64_t json_field_reader::unsigned_or(const json &object,
                                             std::string_view key,
                                             std::uint64_t fallback) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : unsigned_value(*value);
}

std::int64_t json_field_reader::integer_or(const json &object,
                                           std::string_view key,
                                           std::int64_t fallback) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : signed_value(*value, fallback);
}

std::uint32_t json_field_reader::uint32_or(const json &object,
                                           std::string_view key,
                                           std::uint32_t fallback) {
    return static_cast<std::uint32_t>(
        std::min<std::uint64_t>(unsigned_or(object, key, fallback),
                                std::numeric_limits<std::uint32_t>::max()));
}

std::int32_t json_field_reader::int32_or(const json &object,
                                         std::string_view key,
                                         std::int32_t fallback) {
    return static_cast<std::int32_t>(
        std::clamp<std::int64_t>(integer_or(object, key, fallback),
                                 std::numeric_limits<std::int32_t>::min(),
                                 std::numeric_limits<std::int32_t>::max()));
}

std::uint16_t json_field_reader::uint16_or(const json &object,
                                           std::string_view key,
                                           std::uint16_t fallback) {
    return static_cast<std::uint16_t>(
        std::min<std::uint64_t>(unsigned_or(object, key, fallback),
                                std::numeric_limits<std::uint16_t>::max()));
}

std::uint8_t json_field_reader::byte_value(const json &value,
                                           std::uint8_t fallback) {
    if (!value.is_number_integer()) {
        return fallback;
    }

    return static_cast<std::uint8_t>(std::min<std::uint64_t>(
        unsigned_value(value), std::numeric_limits<std::uint8_t>::max()));
}

std::uint8_t json_field_reader::byte_or(const json &object,
                                        std::string_view key,
                                        std::uint8_t fallback) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : byte_value(*value, fallback);
}

bool json_field_reader::boolean_value(const json &value, bool fallback) {
    if (value.is_boolean()) {
        return value.get<bool>();
    }

    if (value.is_number_integer()) {
        // Every other reader sees a non-zero number as a value, so a negative
        // one reads true here too; folding it through `unsigned_value` would
        // quietly turn `-1` into false.
        return signed_value(value, 0) != 0;
    }

    return fallback;
}

bool json_field_reader::boolean_or(const json &object, std::string_view key,
                                   bool fallback) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : boolean_value(*value, fallback);
}

std::string json_field_reader::text_or(const json &object,
                                       std::string_view key) {
    const auto value = object.find(key);

    if (value == object.end() || !value->is_string()) {
        return {};
    }

    return value->get<std::string>();
}
} // namespace manotete::game::data
