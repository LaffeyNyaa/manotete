#ifndef MANOTETE_ENGINE_INFERENCE_BRIDGE_H
#define MANOTETE_ENGINE_INFERENCE_BRIDGE_H

#include <cstddef>
#include <functional>
#include <memory>
#include <string>

#include "manotete/engine/core/term.h"

namespace manotete::engine::inference {
using core::term;

/// Translation backed by the shared inference library.
class bridge {
  public:
    /// Reports whether the shared library and the translation model are
    /// present.
    static bool translation_available();

    /// Opens a session hosting only the translation model.
    /// @throws std::runtime_error or std::bad_alloc when the module or the
    /// translation model is missing or the session cannot be created.
    static std::unique_ptr<bridge>
    translation_only(const std::function<bool()> &cancelled);

    ~bridge();
    bridge(const bridge &) = delete;
    bridge &operator=(const bridge &) = delete;
    bridge(bridge &&) = delete;
    bridge &operator=(bridge &&) = delete;

    /// Loads the translation model; returns false when cancelled or on failure.
    /// @throws std::bad_alloc when a container or string grows.
    bool load_translation(const std::function<bool()> &cancelled);

    [[nodiscard]] bool translation_ready() const;

    /// Translates text using the glossary terms; returns false when cancelled
    /// or on failure.
    /// @throws std::bad_alloc when a container or string grows.
    bool translate(const std::string &text, const std::string &target_language,
                   const term *terms, std::size_t term_count,
                   const std::function<bool()> &cancelled,
                   std::string &out_text);

  private:
    struct impl;

    /// Adopts a session this class opened itself. Private because a public
    /// signature taking the state would hand `impl` out through the header.
    explicit bridge(std::unique_ptr<impl> state);

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::inference

#endif // MANOTETE_ENGINE_INFERENCE_BRIDGE_H
