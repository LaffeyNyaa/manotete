#include "manotete/game/core/recording_flow.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <random>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/net_driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/playback.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/menu_background.h"
#include "manotete/game/ui/screens.h"

namespace manotete::game::core {
namespace {
/// How fast the black cover of the main menu fades away once the background
/// recording is ready.
constexpr float menu_cover_speed = 4.0F;

/// The random source behind the menu backdrop's recording rotation.
struct rotation_random {
    std::mt19937_64 &engine() { return random_engine; }

    std::mt19937_64 random_engine{std::random_device{}()};
};

rotation_random &rotation_random_engine() {
    static rotation_random instance;
    return instance;
}

bool failed_before(const state &game, const std::string &directory) {
    return std::ranges::find(game.menu_background_failed, directory) !=
           game.menu_background_failed.end();
}

/// The listed recording `directory` names, or nullptr once the library no
/// longer offers it as playable.
const recording::recording_info *playable_entry(const state &game,
                                                const std::string &directory) {
    if (!game.recordings) {
        return nullptr;
    }

    const auto found = std::ranges::find_if(
        game.recordings->entries(),
        [&directory](const recording::recording_info &entry) {
            return entry.playable && entry.directory == directory;
        });

    return found != game.recordings->entries().end() ? &*found : nullptr;
}

/// Rebuilds the rotation bag from every playable recording. The one playing
/// now stays out so it never runs twice in a row, unless it is the only one
/// left, which is what keeps a library of a single recording alive instead of
/// black after its first end.
void refill_queue(state &game) {
    game.menu_background_queue.clear();

    if (!game.recordings) {
        return;
    }

    std::vector<std::string> candidates;

    for (const recording::recording_info &entry : game.recordings->entries()) {
        if (!entry.playable || failed_before(game, entry.directory)) {
            continue;
        }

        candidates.push_back(entry.directory);
    }

    const bool another =
        std::ranges::any_of(candidates, [&game](const std::string &directory) {
            return directory != game.menu_background_directory;
        });

    for (std::string &directory : candidates) {
        if (another && directory == game.menu_background_directory) {
            continue;
        }

        game.menu_background_queue.push_back(std::move(directory));
    }
}

/// Takes one recording out of the rotation bag and refills it when every
/// recording already played. A directory the library stopped listing is
/// dropped instead of being handed out again, so a deleted package can never
/// turn into a loading loop.
const recording::recording_info *take_queued_recording(state &game) {
    for (;;) {
        if (game.menu_background_queue.empty()) {
            refill_queue(game);

            if (game.menu_background_queue.empty()) {
                return nullptr;
            }
        }

        std::uniform_int_distribution<std::size_t> draw(
            0, game.menu_background_queue.size() - 1);

        const std::size_t index = draw(rotation_random_engine().engine());

        const std::string directory =
            std::move(game.menu_background_queue.at(index));

        game.menu_background_queue.erase(game.menu_background_queue.begin() +
                                         static_cast<std::ptrdiff_t>(index));

        if (const recording::recording_info *entry =
                playable_entry(game, directory);
            entry != nullptr) {
            return entry;
        }
    }
}

/// Drops every directory the library stopped offering and the one playing
/// now, which is the code that keeps the rotation from asking for a package
/// the recording manager already deleted.
void prune_queue(state &game) {
    std::vector<std::string> kept;

    for (const std::string &directory : game.menu_background_queue) {
        if (directory == game.menu_background_directory ||
            playable_entry(game, directory) == nullptr) {
            continue;
        }

        kept.push_back(directory);
    }

    game.menu_background_queue = std::move(kept);
}

/// Releases a backdrop whose own recording vanished from the library, without
/// leaving the menu stuck in a loading state: the backdrop goes away, which
/// releases the voices and the music it started, and the next frame starts the
/// next recording or leaves the menu on plain black. Audio that another owner
/// started in the meantime is left alone.
void release_vanished_backdrop(state &game) {
    game.menu_background_next.reset();
    game.menu_background.reset();

    game.menu_background_directory.clear();

    if (game.current_screen == screen::Menu) {
        game.menu_cover = 1.0F;
    }
}

void swap_menu_background(state &game) {
    game.menu_background = std::move(game.menu_background_next);
    game.menu_background_directory = game.menu_background->directory();
    game.menu_background_failed.clear();
}

/// The recordings a sweep must leave alone because the menu or a replay is
/// playing them right now.
std::vector<std::string> protected_recordings(const state &game) {
    std::vector<std::string> directories;

    if (!game.menu_background_directory.empty()) {
        directories.push_back(game.menu_background_directory);
    }

    if (game.playback != nullptr) {
        directories.push_back(game.playback->directory());
    }

    return directories;
}

/// Queues the worker sweep that removes finished recordings shorter than three
/// minutes.
void queue_short_sweep(state &game) {
    if (game.recordings != nullptr) {
        game.recordings->prune_short(protected_recordings(game));
    }
}

/// Runs the sweep and rescan the menu deferred while its session recording was
/// still finalizing, so the menu stops covering itself only once the too-short
/// recording is gone and the library lists the survivors.
void update_menu_library_cleanup(state &game) {
    if (!game.menu_cleanup_pending || game.recorder != nullptr) {
        return;
    }

    game.menu_cleanup_pending = false;

    if (game.recordings == nullptr) {
        return;
    }

    queue_short_sweep(game);
    game.recordings->refresh();
}

/// Starts the rotation's next recording as the menu backdrop once none is
/// playing and the library has settled.
void begin_menu_background(state &game) {
    if (!game.menu_background_started || game.menu_background != nullptr ||
        (game.recordings != nullptr && game.recordings->busy()) ||
        game.menu_cleanup_pending) {
        return;
    }

    const recording::recording_info *entry = take_queued_recording(game);

    if (entry != nullptr) {
        game.menu_background =
            std::make_unique<ui::menu_background>(game, entry->directory);

        game.menu_background_directory = entry->directory;
    } else if (game.recordings != nullptr &&
               game.current_screen == screen::Menu) {
        game.menu_cover = engine::core::approach(
            game.menu_cover, {.target = 0.0F, .speed = menu_cover_speed},
            game.ui->frame().dt);
    }
}

/// Drops a backdrop whose recording failed to load and remembers it so the
/// rotation skips it.
void drop_failed_background(state &game) {
    const std::string directory = game.menu_background->directory();

    game.menu_background_failed.push_back(directory);

    engine::core::log_warning(engine::i18n::key::logRecordingBackgroundFailed,
                              directory.c_str());

    game.menu_background.reset();
    game.menu_background_directory.clear();

    if (game.current_screen == screen::Menu) {
        game.menu_cover = 1.0F;
    }
}

/// Carries the transition between two backdrops once the current one ended:
/// takes the next queued recording when none is waiting, then swaps it in as
/// soon as it is ready.
void advance_menu_background(state &game) {
    if (game.menu_background_next == nullptr) {
        const recording::recording_info *entry = take_queued_recording(game);

        if (entry == nullptr) {
            release_vanished_backdrop(game);
            return;
        }

        game.menu_background_next =
            std::make_unique<ui::menu_background>(game, entry->directory);

        return;
    }

    game.menu_background_next->update();

    if (game.menu_background_next->ready()) {
        swap_menu_background(game);
    } else if (game.menu_background_next->failed()) {
        game.menu_background_failed.push_back(
            game.menu_background_next->directory());

        game.menu_background_next.reset();
    }
}
} // namespace

play::room *active_play_room(state &game) { return game.active_room; }

play::driver *active_play_driver(state &game) { return game.active_driver; }

bool play_screen_active(const state &game) {
    return game.current_screen == screen::PlayState ||
           game.current_screen == screen::Replay;
}

void start_recording_playback(state &game, const std::string &directory) {
    stop_recording_playback(game);

    game.playback = std::make_unique<recording::playback>(game, directory);
    game.play_loading = true;
    game.play_failed = false;
    game.play_position = 0.0;
    game.play_duration = 0.0;

    play::reset(game);
    set_screen(game, screen::Replay);
}

void stop_recording_playback(state &game) {
    game.playback.reset();
    game.play_loading = false;
    game.play_failed = false;
    game.play_paused = false;
    game.play_seeking = false;
    game.play_position = 0.0;
    game.play_duration = 0.0;
    game.active_room = nullptr;
    game.active_driver = nullptr;
}

void request_replay_seek(state &game, double seconds) {
    if (game.playback != nullptr) {
        game.playback->seek(seconds);
    }
}

void request_replay_pause_toggle(state &game) {
    if (game.playback != nullptr) {
        game.playback->toggle_paused();
    }
}

void begin_session_recording(state &game) { recording::start_recording(game); }

void end_session_recording(state &game) { recording::finish_recording(game); }

void sync_menu_background_library(state &game) {
    if (!game.menu_background_started || game.recordings == nullptr) {
        return;
    }

    prune_queue(game);

    if (game.menu_background_next != nullptr &&
        playable_entry(game, game.menu_background_next->directory()) ==
            nullptr) {
        game.menu_background_next.reset();
    }

    if (game.menu_background_directory.empty() ||
        playable_entry(game, game.menu_background_directory) != nullptr) {
        return;
    }

    release_vanished_backdrop(game);
}

void refresh_menu_background(state &game) {
    const bool finalizing = game.recorder != nullptr;

    if (finalizing) {
        // The session recording still writes its manifest and done marker; a
        // sweep now would skip it forever, and a scan would mistake it for an
        // interrupted session and finalize it behind the recorder's back.
        game.menu_cleanup_pending = true;
    } else {
        queue_short_sweep(game);
    }

    if (game.menu_background_started) {
        return;
    }

    game.menu_background_started = true;
    game.menu_background_failed.clear();
    game.menu_cover = 1.0F;

    if (game.recordings != nullptr && !finalizing) {
        game.recordings->refresh();
    }

    sync_menu_background_library(game);
}

/// Drops both backdrops, which releases the voices and the music they started
/// while leaving the audio another owner already took over untouched.
void stop_menu_background(state &game) {
    game.menu_background_next.reset();
    game.menu_background.reset();
    game.menu_background_queue.clear();
    game.menu_background_failed.clear();

    game.menu_background_started = false;
    game.menu_background_directory.clear();

    if (game.current_screen != screen::Menu) {
        game.menu_cover = 0.0F;
    }
}

void update_menu_background(state &game) {
    if (game.recordings != nullptr) {
        game.recordings->update();
    }

    sync_menu_background_library(game);

    const bool menu_visible = game.current_screen == screen::Menu;

    if (!menu_visible) {
        game.menu_cover = engine::core::approach(
            game.menu_cover, {.target = 0.0F, .speed = menu_cover_speed},
            game.ui->frame().dt);
    }

    begin_menu_background(game);

    if (game.menu_background == nullptr) {
        return;
    }

    game.menu_background->update();

    if (game.menu_background->failed()) {
        drop_failed_background(game);
        return;
    }

    if (game.menu_background->ready() && menu_visible) {
        game.menu_cover = engine::core::approach(
            game.menu_cover, {.target = 0.0F, .speed = menu_cover_speed},
            game.ui->frame().dt);
    }

    if (game.menu_background->ended()) {
        advance_menu_background(game);
    }
}

void draw_menu_background(state &game) {
    if (game.current_screen != screen::Menu) {
        return;
    }

    engine::ui::frame_state &frame = game.ui->frame();

    if (game.menu_background != nullptr && game.menu_background->ready()) {
        game.menu_background->draw(frame);
        return;
    }

    frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);
}

void update_recording_flow(state &game) {
    if (game.playback != nullptr) {
        game.playback->update();

        const recording::playback::status current = game.playback->state();

        game.play_loading = current == recording::playback::status::Loading;
        game.play_failed = current == recording::playback::status::Failed;
        game.play_paused = game.playback->paused();
        game.play_seeking = game.playback->busy();
        game.play_position = game.playback->position();
        game.play_duration = game.playback->duration();
        game.active_room = &game.playback->room();
        game.active_driver = game.playback.get();

        if (current == recording::playback::status::Failed &&
            game.current_screen == screen::Replay) {
            const std::string error = game.playback->error();

            ui::show_error(game,
                           std::string(engine::i18n::tr(
                               engine::i18n::key::recordingErrorOpen)),
                           error);

            stop_recording_playback(game);
            set_screen(game, screen::RecordingManager);
        }
    } else if (game.session != nullptr) {
        if (game.session_driver == nullptr ||
            &game.session_driver->session() != game.session.get()) {
            game.session_driver =
                std::make_unique<play::net_driver>(*game.session);
        }

        game.active_room = game.session.get();
        game.active_driver = game.session_driver.get();
        game.play_loading = false;
        game.play_failed = false;
    } else {
        game.session_driver.reset();
        game.active_room = nullptr;
        game.active_driver = nullptr;
    }

    recording::update_recording(game);
    update_menu_library_cleanup(game);
    update_menu_background(game);
}
} // namespace manotete::game::core
