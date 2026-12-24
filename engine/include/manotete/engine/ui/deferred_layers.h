#ifndef MANOTETE_ENGINE_UI_DEFERRED_LAYERS_H
#define MANOTETE_ENGINE_UI_DEFERRED_LAYERS_H

#include <functional>
#include <memory>
#include <vector>

namespace manotete::engine::ui {
/// Callbacks painted after the screen, in front of the screen cover, or both.
class deferred_layers {
  public:
    deferred_layers();
    ~deferred_layers();
    deferred_layers(const deferred_layers &) = delete;
    deferred_layers &operator=(const deferred_layers &) = delete;
    deferred_layers(deferred_layers &&) = delete;
    deferred_layers &operator=(deferred_layers &&) = delete;

    /// Popups such as dropdown panels, drawn after the screen they belong to.
    /// @throws std::bad_alloc when a container grows.
    void queue_popup(std::function<void()> callback);

    void queue_readout(std::function<void()> callback);

    /// Moves the queued popups out for a sweep; popups may queue further
    /// popups while they run, so each sweep draws a layer above the previous
    /// one instead of invalidating the list being iterated.
    /// @throws std::bad_alloc when a container grows.
    std::vector<std::function<void()>> take_popups();

    /// Moves the readouts out for a sweep.
    /// @throws std::bad_alloc when a container grows.
    std::vector<std::function<void()>> take_readouts();

    void clear_popups();
    [[nodiscard]] bool has_popups() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_DEFERRED_LAYERS_H
