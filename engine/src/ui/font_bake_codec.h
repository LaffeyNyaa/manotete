#ifndef MANOTETE_ENGINE_UI_FONT_BAKE_CODEC_H
#define MANOTETE_ENGINE_UI_FONT_BAKE_CODEC_H

#include <cstdint>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/text_rasterizer.h"

namespace manotete::engine::ui::detail {
/// The font bake file's format: one fingerprint, the glyph table and the
/// compressed stream behind it. Bytes are read and written exactly as a real
/// bake produced them, because the file outlives the process that wrote it.
class font_bake_codec {
  public:
    /// Everything that changes baked glyph output folded into one value: the
    /// font file contents, the game version, anything the bake rule reads and
    /// the tag that retires files written by a different layout.
    /// @param fonts The font set the glyphs are baked from.
    /// @param game_version The running game's version string.
    /// @return The fingerprint naming this bake's cache file.
    static std::uint64_t fingerprint(const font_set &fonts,
                                     std::string_view game_version);

    /// The whole file for one fingerprint, byte-deterministic for the same
    /// entries.
    /// @param fingerprint The value the file's header carries.
    /// @param entries The baked glyphs to store, texels included.
    /// @return The file's bytes, or an empty vector when there is nothing
    /// worth writing or a guard rail refuses the table.
    /// @throws std::bad_alloc when a container or string grows.
    static std::vector<std::uint8_t>
    encode(std::uint64_t fingerprint,
           const std::unordered_map<std::uint64_t, baked_glyph> &entries);

    /// The entries a file holds, or nothing when the bytes are corrupt,
    /// truncated, not this fingerprint's, or claim more than a real bake could
    /// produce, so a rejected file makes the caller bake normally.
    /// @param fingerprint The value the file's header must carry.
    /// @param bytes The whole file as read from disk.
    /// @return The stored glyphs, or nullopt when the file is unusable.
    /// @throws std::bad_alloc when a container or string grows.
    static std::optional<std::unordered_map<std::uint64_t, baked_glyph>>
    decode(std::uint64_t fingerprint, core::const_byte_span bytes);

  private:
    struct impl;
};
} // namespace manotete::engine::ui::detail

#endif // MANOTETE_ENGINE_UI_FONT_BAKE_CODEC_H
