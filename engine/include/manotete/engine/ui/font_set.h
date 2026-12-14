#ifndef MANOTETE_ENGINE_UI_FONT_SET_H
#define MANOTETE_ENGINE_UI_FONT_SET_H

#include <cstdint>
#include <memory>
#include <vector>

namespace manotete::engine::ui {
/** One font file read from the device, kept in memory so FreeType can open a
    face on it directly and never has to go back to the file. */
struct font_blob {
    std::vector<std::uint8_t> bytes;
};

/** The files the interface draws with; roles that name the same file share one
    blob, and a role the device has no font for stays empty. */
struct font_set {
    std::shared_ptr<const font_blob> body;
    std::shared_ptr<const font_blob> title;
    std::shared_ptr<const font_blob> fallback;
};

/** Finds the three font files and reads each of them once. */
font_set load_font_set();
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FONT_SET_H
