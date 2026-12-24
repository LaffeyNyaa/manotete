#include "manotete/game/core/menu_backdrop.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <random>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/playback.h"
#include "manotete/game/ui/menu_background.h"

namespace manotete::game::core {
namespace {
/// How fast the black cover of the main menu fades away once the background
/// recording is ready.
constexpr float menu_cover_speed = 4.0F;
} // namespace

struct menu_backdrop::impl {
    game *owner;
    std::unique_ptr<ui::menu_background> menu_background;
    std::unique_ptr<ui::menu_background> menu_background_next;
    std::vector<std::string> menu_background_queue;
    std::vector<std::string> menu_background_failed;
    std::string menu_background_directory;
    bool menu_background_started = false;
    bool menu_cleanup_pending = false;
    std::mt19937_64 random_engine{std::random_device{}()};

    explicit impl(game &owner_ref) : owner(&owner_ref) {}

    [[nodiscard]] bool failed_before(const std::string &directory) const {
        return std::ranges::find(menu_background_failed, directory) !=
               menu_background_failed.end();
    }

    /// The listed recording `directory` names, or nullptr once the library no
    /// longer offers it as playable.
    /// @param directory Recording directory name, relative to the library root.
    /// @return Borrowed result, or nullptr when none is available.
    /// @throws std::bad_alloc when allocating state or buffers.
    [[nodiscard]] const recording::recording_info *
    playable_entry(const std::string &directory) const {
        const recording::library *library = owner->recordings().library();

        if (library == nullptr) {
            return nullptr;
        }

        const auto found = std::ranges::find_if(
            library->entries(),
            [&directory](const recording::recording_info &entry) {
                return entry.playable && entry.directory == directory;
            });

        return found != library->entries().end() ? &*found : nullptr;
    }

    /// Rebuilds the rotation bag from every playable recording. The one playing
    /// now stays out so it never runs twice in a row, unless it is the only one
    /// left, which is what keeps a library of a single recording alive instead
    /// of black after its first end.
    /// @throws std::bad_alloc when allocating state or buffers.
    void refill_queue() {
        menu_background_queue.clear();

        const recording::library *library = owner->recordings().library();

        if (library == nullptr) {
            return;
        }

        std::vector<std::string> candidates;

        for (const recording::recording_info &entry : library->entries()) {
            if (!entry.playable || failed_before(entry.directory)) {
                continue;
            }

            candidates.push_back(entry.directory);
        }

        const bool another = std::ranges::any_of(
            candidates, [this](const std::string &directory) {
                return directory != menu_background_directory;
            });

        for (std::string &directory : candidates) {
            if (another && directory == menu_background_directory) {
                continue;
            }

            menu_background_queue.push_back(std::move(directory));
        }
    }

    /// Takes one recording out of the rotation bag and refills it when every
    /// recording already played. A directory the library stopped listing is
    /// dropped instead of being handed out again, so a deleted package can
    /// never turn into a loading loop.
    /// @return Borrowed result, or nullptr when none is available.
    /// @throws std::bad_alloc when allocating state or buffers.
    const recording::recording_info *take_queued_recording() {
        for (;;) {
            if (menu_background_queue.empty()) {
                refill_queue();

                if (menu_background_queue.empty()) {
                    return nullptr;
                }
            }

            std::uniform_int_distribution<std::size_t> draw(
                0, menu_background_queue.size() - 1);

            const std::size_t index = draw(random_engine);

            const std::string directory =
                std::move(menu_background_queue.at(index));

            menu_background_queue.erase(menu_background_queue.begin() +
                                        static_cast<std::ptrdiff_t>(index));

            if (const recording::recording_info *entry =
                    playable_entry(directory);
                entry != nullptr) {
                return entry;
            }
        }
    }

    /// Drops every directory the library stopped offering and the one playing
    /// now, which is the code that keeps the rotation from asking for a package
    /// the recording manager already deleted.
    /// @throws std::bad_alloc when allocating state or buffers.
    void prune_queue() {
        std::vector<std::string> kept;

        for (const std::string &directory : menu_background_queue) {
            if (directory == menu_background_directory ||
                playable_entry(directory) == nullptr) {
                continue;
            }

            kept.push_back(directory);
        }

        menu_background_queue = std::move(kept);
    }

    /// Releases a backdrop whose own recording vanished from the library,
    /// without leaving the menu stuck in a loading state: the backdrop goes
    /// away, which releases the voices and the music it started, and the next
    /// frame starts the next recording or leaves the menu on plain black. Audio
    /// that another owner started in the meantime is left alone.
    void release_vanished_backdrop() {
        menu_background_next.reset();
        menu_background.reset();

        menu_background_directory.clear();

        if (owner->screens().current_screen() == screen::Menu) {
            owner->screens().set_cover(1.0F);
        }
    }

    void swap_menu_background() {
        menu_background = std::move(menu_background_next);
        menu_background_directory = menu_background->directory();
        menu_background_failed.clear();
    }

    /// The recordings a sweep must leave alone because the menu or a replay is
    /// playing them right now.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    [[nodiscard]] std::vector<std::string> protected_recordings() const {
        std::vector<std::string> directories;

        if (!menu_background_directory.empty()) {
            directories.push_back(menu_background_directory);
        }

        const recording::playback *current = owner->recordings().playback();

        if (current != nullptr) {
            directories.push_back(current->directory());
        }

        return directories;
    }

    /// Queues the worker sweep that removes finished recordings shorter than
    /// three minutes.
    /// @throws std::exception when a called operation fails or allocates.
    void queue_short_sweep() const {
        recording::library *library = owner->recordings().library();

        if (library != nullptr) {
            library->prune_short(protected_recordings());
        }
    }

    /// Runs the sweep and rescan the menu deferred while its session recording
    /// was still finalizing, so the menu stops covering itself only once the
    /// too-short recording is gone and the library lists the survivors.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    void update_cleanup() {
        if (!menu_cleanup_pending ||
            owner->recordings().recorder() != nullptr) {
            return;
        }

        menu_cleanup_pending = false;

        recording::library *library = owner->recordings().library();

        if (library == nullptr) {
            return;
        }

        queue_short_sweep();
        library->refresh();
    }

    /// Starts the rotation's next recording as the menu backdrop once none is
    /// playing and the library has settled.
    /// @throws std::bad_alloc when allocating state or buffers.
    void begin_menu_background() {
        recording::library *library = owner->recordings().library();

        if (!menu_background_started || menu_background != nullptr ||
            (library != nullptr && library->busy()) || menu_cleanup_pending) {
            return;
        }

        const recording::recording_info *entry = take_queued_recording();

        if (entry != nullptr) {
            menu_background =
                std::make_unique<ui::menu_background>(*owner, entry->directory);

            menu_background_directory = entry->directory;
        } else if (library != nullptr &&
                   owner->screens().current_screen() == screen::Menu) {
            owner->screens().approach_cover(
                0.0F, menu_cover_speed, owner->ui()->frame().metrics().dt());
        }
    }

    /// Drops a backdrop whose recording failed to load and remembers it so the
    /// rotation skips it.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    void drop_failed_background() {
        const std::string directory = menu_background->directory();

        menu_background_failed.push_back(directory);

        engine::core::log_warning(
            engine::i18n::key::logRecordingBackgroundFailed, directory.c_str());

        menu_background.reset();
        menu_background_directory.clear();

        if (owner->screens().current_screen() == screen::Menu) {
            owner->screens().set_cover(1.0F);
        }
    }

    /// Carries the transition between two backdrops once the current one
    /// ended: takes the next queued recording when none is waiting, then swaps
    /// it in as soon as it is ready.
    /// @throws std::bad_alloc when allocating state or buffers.
    void advance_menu_background() {
        if (menu_background_next == nullptr) {
            const recording::recording_info *entry = take_queued_recording();

            if (entry == nullptr) {
                release_vanished_backdrop();
                return;
            }

            menu_background_next =
                std::make_unique<ui::menu_background>(*owner, entry->directory);

            return;
        }

        menu_background_next->update();

        if (menu_background_next->ready()) {
            swap_menu_background();
        } else if (menu_background_next->failed()) {
            menu_background_failed.push_back(menu_background_next->directory());
            menu_background_next.reset();
        }
    }

    void sync_library() {
        if (!menu_background_started ||
            owner->recordings().library() == nullptr) {
            return;
        }

        prune_queue();

        if (menu_background_next != nullptr &&
            playable_entry(menu_background_next->directory()) == nullptr) {
            menu_background_next.reset();
        }

        if (menu_background_directory.empty() ||
            playable_entry(menu_background_directory) != nullptr) {
            return;
        }

        release_vanished_backdrop();
    }

    void refresh() {
        const bool finalizing = owner->recordings().recorder() != nullptr;

        if (finalizing) {
            // The session recording still writes its manifest and done marker;
            // a sweep now would skip it forever, and a scan would mistake it
            // for an interrupted session and finalize it behind the recorder's
            // back.
            menu_cleanup_pending = true;
        } else {
            queue_short_sweep();
        }

        if (menu_background_started) {
            return;
        }

        menu_background_started = true;
        menu_background_failed.clear();
        owner->screens().set_cover(1.0F);

        recording::library *library = owner->recordings().library();

        if (library != nullptr && !finalizing) {
            library->refresh();
        }

        sync_library();
    }

    /// Drops both backdrops, which releases the voices and the music they
    /// started while leaving the audio another owner already took over
    /// untouched.
    void stop() {
        menu_background_next.reset();
        menu_background.reset();
        menu_background_queue.clear();
        menu_background_failed.clear();

        menu_background_started = false;
        menu_background_directory.clear();

        if (owner->screens().current_screen() != screen::Menu) {
            owner->screens().set_cover(0.0F);
        }
    }

    void update() {
        recording::library *library = owner->recordings().library();

        if (library != nullptr) {
            library->update();
        }

        sync_library();

        const bool menu_visible =
            owner->screens().current_screen() == screen::Menu;

        if (!menu_visible) {
            owner->screens().approach_cover(
                0.0F, menu_cover_speed, owner->ui()->frame().metrics().dt());
        }

        begin_menu_background();

        if (menu_background == nullptr) {
            return;
        }

        menu_background->update();

        if (menu_background->failed()) {
            drop_failed_background();
            return;
        }

        if (menu_background->ready() && menu_visible) {
            owner->screens().approach_cover(
                0.0F, menu_cover_speed, owner->ui()->frame().metrics().dt());
        }

        if (menu_background->ended()) {
            advance_menu_background();
        }
    }

    void draw() const {
        if (owner->screens().current_screen() != screen::Menu) {
            return;
        }

        engine::ui::frame &frame = owner->ui()->frame();

        if (menu_background != nullptr && menu_background->ready()) {
            menu_background->draw(frame);
            return;
        }

        frame.surfaces().draw().fill(frame.metrics().viewport(),
                                     engine::ui::theme::backdrop);
    }

    void shutdown() {
        menu_background_next.reset();
        menu_background.reset();
    }
};

menu_backdrop::menu_backdrop(game &owner)
    : impl_(std::make_unique<impl>(owner)) {}

menu_backdrop::~menu_backdrop() = default;

void menu_backdrop::refresh() { impl_->refresh(); }

void menu_backdrop::update() { impl_->update(); }

void menu_backdrop::stop() { impl_->stop(); }

void menu_backdrop::draw() { impl_->draw(); }

void menu_backdrop::sync_library() { impl_->sync_library(); }

void menu_backdrop::update_cleanup() { impl_->update_cleanup(); }

void menu_backdrop::shutdown() { impl_->shutdown(); }

std::size_t menu_backdrop::pick_random(std::size_t count) {
    std::uniform_int_distribution<std::size_t> draw(0, count - 1);
    return draw(impl_->random_engine);
}

bool menu_backdrop::started() const { return impl_->menu_background_started; }

void menu_backdrop::set_started(bool value) {
    impl_->menu_background_started = value;
}

bool menu_backdrop::cleanup_pending() const {
    return impl_->menu_cleanup_pending;
}

void menu_backdrop::set_cleanup_pending(bool value) {
    impl_->menu_cleanup_pending = value;
}

const std::string &menu_backdrop::directory() const {
    return impl_->menu_background_directory;
}

ui::menu_background *menu_backdrop::current() {
    return impl_->menu_background.get();
}

ui::menu_background *menu_backdrop::next() {
    return impl_->menu_background_next.get();
}

std::unique_ptr<ui::menu_background> &menu_backdrop::next_slot() {
    return impl_->menu_background_next;
}

std::vector<std::string> &menu_backdrop::queue() {
    return impl_->menu_background_queue;
}

std::vector<std::string> &menu_backdrop::failed() {
    return impl_->menu_background_failed;
}
} // namespace manotete::game::core
