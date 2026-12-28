#include "manotete/game/net/server_address.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>

namespace manotete::game::net {
namespace {
std::string_view trim_spaces(std::string_view text) {
    std::size_t begin = 0;

    while (begin < text.size() && text.at(begin) == ' ') {
        ++begin;
    }

    std::size_t end = text.size();

    while (end > begin && text.at(end - 1) == ' ') {
        --end;
    }

    return text.substr(begin, end - begin);
}

std::size_t port_digit_count(std::uint16_t port) {
    std::size_t digits = 1;
    std::uint32_t value = port;

    while (value >= 10) {
        value /= 10;
        ++digits;
    }

    return digits;
}

std::optional<std::uint16_t> parse_port(std::string_view text) {
    if (text.empty()) {
        return std::nullopt;
    }

    std::uint32_t value = 0;

    for (const char digit : text) {
        if (digit < '0' || digit > '9') {
            return std::nullopt;
        }

        value = (value * 10) + static_cast<std::uint32_t>(digit - '0');

        if (value > 65535) {
            return std::nullopt;
        }
    }

    if (value == 0) {
        return std::nullopt;
    }

    return static_cast<std::uint16_t>(value);
}
} // namespace

bool server_address_parser::parse(std::string_view text, std::span<char> host,
                                  std::uint16_t &port) {
    if (host.data() == nullptr || host.empty()) {
        return false;
    }

    const std::size_t capacity = host.size();
    const std::string_view trimmed = trim_spaces(text);

    if (trimmed.empty()) {
        return false;
    }

    std::string_view host_text = trimmed;
    std::uint16_t parsed_port = default_join_port;

    const std::size_t colon = trimmed.rfind(':');

    if (colon != std::string_view::npos) {
        host_text = trimmed.substr(0, colon);

        const std::optional<std::uint16_t> parsed =
            parse_port(trimmed.substr(colon + 1));

        if (!parsed.has_value()) {
            return false;
        }

        parsed_port = *parsed;
    }

    if (host_text.empty() || host_text.size() >= capacity ||
        host_text.find(':') != std::string_view::npos) {
        return false;
    }

    if (host_text.size() + 1 + port_digit_count(parsed_port) >=
        server_address_capacity) {
        return false;
    }

    const std::span<char> out{host.data(), server_address_capacity};

    std::ranges::copy(host_text, out.begin());
    out.subspan(host_text.size(), 1).front() = '\0';
    port = parsed_port;
    return true;
}

std::string make_server_address(std::string_view host, std::uint16_t port) {
    std::string address(trim_spaces(host));

    address.push_back(':');
    address += std::to_string(static_cast<unsigned>(port));
    return address;
}

std::string server_address_parser::canonical(std::string_view text) {
    std::array<char, server_address_capacity> host{};
    std::uint16_t port = 0;

    if (!parse(text, host, port)) {
        return {};
    }

    return make_server_address(host.data(), port);
}
} // namespace manotete::game::net
