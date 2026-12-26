#include "manotete/engine/ui/font_bake_cache.h"

#include <cstdint>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/ui/font_bake_codec.h"

namespace manotete::engine::ui {
std::uint64_t font_bake_fingerprint(const font_set &fonts,
                                    std::string_view game_version) {
    return detail::font_bake_codec::fingerprint(fonts, game_version);
}

std::vector<std::uint8_t> font_bake_encode(
    std::uint64_t fingerprint,
    const std::unordered_map<std::uint64_t, baked_glyph> &entries) {
    return detail::font_bake_codec::encode(fingerprint, entries);
}

std::optional<std::unordered_map<std::uint64_t, baked_glyph>>
font_bake_decode(std::uint64_t fingerprint, core::const_byte_span bytes) {
    return detail::font_bake_codec::decode(fingerprint, bytes);
}
} // namespace manotete::engine::ui
