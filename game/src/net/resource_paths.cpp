#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/resource_store_state.h"

namespace manotete::game::net {
namespace {
constexpr std::size_t max_extension_length = 16;

bool is_extension_char(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9');
}
} // namespace

std::string_view extension_of(std::string_view rel) {
    const std::size_t dot = rel.find_last_of('.');

    if (dot == std::string_view::npos || dot + 1 >= rel.size() ||
        rel.size() - dot > max_extension_length) {
        return {};
    }

    for (std::size_t index = dot + 1; index < rel.size(); ++index) {
        if (!is_extension_char(rel.at(index))) {
            return {};
        }
    }

    return rel.substr(dot);
}

bool is_safe_rel(std::string_view rel) {
    if (rel.empty() || rel.size() > rel_capacity || rel.front() == '/' ||
        rel.back() == '/') {
        return false;
    }

    std::size_t start = 0;

    while (start < rel.size()) {
        const std::size_t end = rel.find('/', start);

        const std::size_t length =
            end == std::string_view::npos ? rel.size() - start : end - start;

        if (length == 0) {
            return false;
        }

        bool all_dots = true;

        for (std::size_t index = start; index < start + length; ++index) {
            const char ch = rel.at(index);

            if (ch == '\\' || ch == ':' || ch == '\0') {
                return false;
            }

            if (ch != '.') {
                all_dots = false;
            }
        }

        if (all_dots) {
            return false;
        }

        if (end == std::string_view::npos) {
            break;
        }

        start = end + 1;
    }

    return true;
}

std::string rel_key(std::uint32_t owner, std::string_view rel) {
    std::string key;
    key.reserve(rel.size() + sizeof(owner));

    for (int shift = 24; shift >= 0; shift -= 8) {
        key.push_back(static_cast<char>(
            (owner >> static_cast<std::uint32_t>(shift)) & 0xFFU));
    }

    key.append(rel);
    return key;
}

bool hash_equals(const engine::core::const_byte_span left,
                 const engine::core::const_byte_span right) {
    return left.size() == hash_size && right.size() == hash_size &&
           SDL_memcmp(left.data(), right.data(), hash_size) == 0;
}

std::string digest_key(engine::core::const_byte_span hash) {
    std::string key;
    key.reserve(hash.size());

    for (const std::byte unit : hash) {
        key.push_back(static_cast<char>(unit));
    }

    return key;
}
} // namespace manotete::game::net
