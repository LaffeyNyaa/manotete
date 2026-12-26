#ifndef MANOTETE_ENGINE_UI_FONT_DISCOVERY_H
#define MANOTETE_ENGINE_UI_FONT_DISCOVERY_H

#include <string>

namespace manotete::engine::ui::detail {
/// Locates the font files the interface renders with: the known system names
/// first, and otherwise a scan of the platform's font folders that keeps the
/// face covering the most of the scripts an interface needs.
class font_discovery {
  public:
    /// The first known body font that exists, or the best face the folder scan
    /// finds.
    /// @return The font path, or empty when this machine has no usable font.
    /// @throws std::bad_alloc when a container or string grows.
    static std::string find_body();

    /// The first known title font that exists, falling back to the body font so
    /// a device with one face still has both roles.
    /// @return The font path, or empty when this machine has no usable font.
    /// @throws std::bad_alloc when a container or string grows.
    static std::string find_title();

    /// The best face the folder scan finds, ignoring the known name lists,
    /// which is the face a code point the body font lacks is drawn from.
    /// @return The font path, or empty when the scan finds nothing.
    /// @throws std::bad_alloc when a container or string grows.
    static std::string find_fallback();

  private:
    struct impl;
};
} // namespace manotete::engine::ui::detail

#endif // MANOTETE_ENGINE_UI_FONT_DISCOVERY_H
