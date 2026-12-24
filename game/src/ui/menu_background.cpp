#include "manotete/game/ui/menu_background.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/recording/playback.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/menu_background_stage.h"
#include "manotete/game/ui/menu_background_subtitle.h"
#include "manotete/game/ui/menu_scene_choice.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/stage_sprite_layout.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using play::stage_motion::sprite_minimum_opacity;

/// The backdrop never starts inside the last stretch of a recording, or it
/// would pick another recording just as the menu settles.
constexpr double start_margin_seconds = 30.0;

/// How long before a chosen utterance the backdrop starts, so the menu opens
/// just before somebody speaks instead of landing in the middle of the
/// silence.
constexpr double utterance_lead_seconds = 3.0;

/// How long the backdrop watches one scene before it switches.
constexpr double camera_interval_seconds = 5.0;

/// The watched-scene switch fades through black over the same duration as the
/// played game's scene transition.
constexpr float scene_fade_seconds = 0.35F;

/// Silence that has to follow an audible voice before the camera may leave the
/// scene, so a line is never cut in the middle.
constexpr double camera_voice_pause_seconds = 5.0;

/// How long a text-only line stays the focus of the camera after it appeared;
/// aligned with the subtitle so the text is gone before the scene changes.
constexpr double camera_text_pause_ms = 7000.0;
} // namespace

struct menu_background::impl {
    /// The black mask one watched-scene switch fades through, matching the
    /// played game's scene transition: fade out, switch at full black, fade
    /// in.
    enum class scene_fade_phase : std::uint8_t { None, Out, Black, In };

    core::game *game = nullptr;
    std::string directory;
    std::unique_ptr<recording::playback> playback;
    std::mt19937 random{std::random_device{}()};

    bool started = false;
    bool ready = false;
    bool failed = false;

    /// Set once the first watched scene was picked on the settled seek.
    bool scene_picked = false;

    double camera_elapsed = 0.0;
    double camera_interval = camera_interval_seconds;
    std::uint64_t switch_ms = 0;
    bool voice_wait = false;
    double no_voice_elapsed = 0.0;

    scene_fade_phase scene_fade = scene_fade_phase::None;
    float scene_fade_alpha = 0.0F;
    std::optional<int> pending_scene;

    menu_subtitle subtitle;
    menu_stage_images stage;

    double random_between(double low, double high) {
        std::uniform_real_distribution<double> distribution(low, high);
        return distribution(random);
    }

    [[nodiscard]] std::uint64_t position_ms() const {
        return static_cast<std::uint64_t>(playback->position() * 1000.0);
    }

    /// The scene the camera should watch next; empty keeps the camera where it
    /// is when the map has no other scene.
    /// @param current Currently selected value or position.
    /// @return The requested value, or nullopt when none is available.
    std::optional<int> choose_camera_scene(std::optional<int> current) {
        return choose_scene(
            playback->room(),
            {.current = current, .speaking = menu_subtitle_scene(subtitle)},
            random);
    }

    /// Starts three seconds before one randomly chosen utterance, so the menu
    /// opens just before somebody speaks; a recording without any utterance
    /// starts at a random point instead. The scene itself is picked once that
    /// seek settled, and the menu stays black until playback reports the
    /// re-derived state. A recording shorter than the start margin would end
    /// before it shows anything, so it is reported as failed and the rotation
    /// moves on.
    /// @throws std::bad_alloc when allocating state or buffers.
    void start() {
        started = true;

        if (playback->duration() <= start_margin_seconds) {
            failed = true;
            return;
        }

        const double latest =
            std::max(0.0, playback->duration() - start_margin_seconds);

        const std::vector<std::uint64_t> times = playback->utterance_times_ms();

        std::vector<double> starts;
        starts.reserve(times.size());

        std::ranges::transform(
            times, std::back_inserter(starts), [](std::uint64_t time_ms) {
                const double start_seconds =
                    std::max(0.0, (static_cast<double>(time_ms) / 1000.0) -
                                      utterance_lead_seconds);

                return start_seconds;
            });

        double earliest =
            starts.empty() ? -1.0 : *std::ranges::min_element(starts);

        std::erase_if(starts, [latest](double start_seconds) {
            return start_seconds > latest;
        });

        double seek_seconds = random_between(0.0, latest);

        if (!starts.empty()) {
            std::uniform_int_distribution<std::size_t> distribution(
                0, starts.size() - 1);

            seek_seconds = starts.at(distribution(random));
        } else if (earliest >= 0.0) {
            seek_seconds = earliest;
        }

        playback->set_paused(false);
        playback->seek(seek_seconds);

        switch_ms = static_cast<std::uint64_t>(seek_seconds * 1000.0);
        camera_elapsed = 0.0;
        camera_interval = camera_interval_seconds;
        voice_wait = false;
        no_voice_elapsed = 0.0;

        menu_background_subtitle_helpers::reset_menu_subtitle(subtitle,
                                                              switch_ms);
    }

    /// Picks the first watched scene on the room the seek settled on, so the
    /// pick judges who stands where at the seek point rather than at the start
    /// of the recording, then waits for that derive and for the textures of the
    /// chosen scene before the menu may fade in.
    /// @throws std::exception when a called operation fails or allocates.
    void await_first_scene() {
        if (playback->busy()) {
            return;
        }

        if (!scene_picked) {
            scene_picked = true;

            const std::optional<int> scene = choose_camera_scene(std::nullopt);

            if (scene.has_value()) {
                playback->set_camera_scene(scene);
            }
        }

        prefetch_watched_resources();

        if (!playback->busy() && watched_resources_ready()) {
            ready = true;
        }
    }

    [[nodiscard]] bool text_pause_pending() const {
        const play::room &state = playback->room();

        if (!state.dialog_active || state.dialog_voice) {
            return false;
        }

        const std::uint64_t dialog_ms = playback->dialog_time_ms();

        if (dialog_ms < switch_ms) {
            return false;
        }

        const double elapsed_ms =
            (playback->position() * 1000.0) - static_cast<double>(dialog_ms);

        return elapsed_ms < camera_text_pause_ms;
    }

    /// Leaves the watched scene without touching the subtitle: the line belongs
    /// to the utterance, not to the scene, so it keeps fading on its own
    /// schedule while the mask hides the change of stage underneath.
    void switch_camera() {
        if (scene_fade != scene_fade_phase::None) {
            return;
        }

        const std::optional<int> current = playback->camera_scene();
        const std::optional<int> next = choose_camera_scene(current);

        camera_elapsed = 0.0;
        camera_interval = camera_interval_seconds;
        voice_wait = false;
        no_voice_elapsed = 0.0;

        if (!next.has_value() || next == current) {
            return;
        }

        pending_scene = next;

        scene_fade = scene_fade_phase::Out;
        scene_fade_alpha = 0.0F;
    }

    /// Fades the watched scene out, switches it at full black once the playback
    /// prepared the new state, and fades it back in.
    /// @param dt Elapsed frame time in seconds.
    /// @throws std::exception when a called operation fails or allocates.
    void advance_scene_fade(double dt) {
        const float step = static_cast<float>(dt) / scene_fade_seconds;

        switch (scene_fade) {
        case scene_fade_phase::None:
            break;

        case scene_fade_phase::Out:
            scene_fade_alpha = std::min(1.0F, scene_fade_alpha + step);

            if (scene_fade_alpha >= 1.0F) {
                scene_fade_alpha = 1.0F;
                scene_fade = scene_fade_phase::Black;

                switch_ms = position_ms();

                if (pending_scene.has_value()) {
                    playback->set_camera_scene(pending_scene);
                    pending_scene = std::nullopt;
                }
            }

            break;

        case scene_fade_phase::Black:
            prefetch_watched_resources();

            if (!playback->busy() && watched_resources_ready()) {
                scene_fade = scene_fade_phase::In;
            }

            break;

        case scene_fade_phase::In:
            scene_fade_alpha = std::max(0.0F, scene_fade_alpha - step);

            if (scene_fade_alpha <= 0.0F) {
                scene_fade_alpha = 0.0F;
                scene_fade = scene_fade_phase::None;
            }

            break;
        }
    }

    /// Leaves the watched scene on a timer, but never while a voice is audible,
    /// while a text-only line is still fresh or in the five seconds after a
    /// voice.
    /// @param dt Elapsed frame time in seconds.
    void advance_camera(double dt) {
        if (scene_fade != scene_fade_phase::None) {
            return;
        }

        camera_elapsed += dt;

        const bool voice = playback->voice_active();

        if (voice_wait) {
            no_voice_elapsed = voice ? 0.0 : no_voice_elapsed + dt;
        }

        if (camera_elapsed < camera_interval) {
            return;
        }

        if (voice) {
            voice_wait = true;
            no_voice_elapsed = 0.0;
            return;
        }

        if (voice_wait) {
            if (no_voice_elapsed < camera_voice_pause_seconds) {
                return;
            }

            voice_wait = false;
        }

        if (text_pause_pending()) {
            return;
        }

        switch_camera();
    }

    [[nodiscard]] double frame_delta() const {
        if (game == nullptr || game->ui() == nullptr) {
            return 0.0;
        }

        return static_cast<double>(game->ui()->frame().metrics().dt());
    }

    [[nodiscard]] std::optional<int> watched_scene() const {
        const play::room &state = playback->room();
        const std::optional<int> scene = state.current_scene();
        return scene.has_value() ? scene : playback->camera_scene();
    }

    /// Starts loading every texture the watched scene draws, so
    /// `watched_resources_ready` can wait for the cache to settle them.
    /// @throws std::bad_alloc when allocating state or buffers.
    void prefetch_watched_resources() const {
        if (game->assets() == nullptr) {
            return;
        }

        const play::room &state = playback->room();
        const std::optional<int> scene = watched_scene();

        const std::string_view image = state.scene_image(scene);

        if (!image.empty()) {
            game->assets()->prefetch(image);
        }

        for (const play::player &member : state.players) {
            if (member.info.in_game == 0 ||
                member.alpha <= sprite_minimum_opacity) {
                continue;
            }

            const std::string &path =
                play::expression_path(member, play::current_expression(member));

            if (!path.empty()) {
                game->assets()->prefetch(path);
            }
        }
    }

    /// The menu only fades in once the background and the sprites of the
    /// watched scene are on the GPU; `settled` also accepts a permanently
    /// failed asset so a broken image cannot hold the menu black forever.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when allocating state or buffers.
    [[nodiscard]] bool watched_resources_ready() const {
        if (game->assets() == nullptr) {
            return true;
        }

        const play::room &state = playback->room();
        const std::optional<int> scene = watched_scene();

        const std::string_view image = state.scene_image(scene);

        if (!image.empty() && !game->assets()->settled(image)) {
            return false;
        }

        return std::ranges::all_of(
            state.players, [this](const play::player &member) {
                if (member.info.in_game == 0 ||
                    member.alpha <= sprite_minimum_opacity) {
                    return true;
                }

                const std::string &path = play::expression_path(
                    member, play::current_expression(member));

                return path.empty() || game->assets()->settled(path);
            });
    }
};

menu_background::menu_background(core::game &game, std::string directory)
    : impl_(std::make_unique<impl>()) {
    impl_->game = &game;
    impl_->directory = directory;

    impl_->playback =
        std::make_unique<recording::playback>(game, std::move(directory));
}

menu_background::~menu_background() = default;

void menu_background::update() {
    impl_->playback->update();

    switch (impl_->playback->state()) {
    case recording::playback::status::Loading:
        return;

    case recording::playback::status::Failed:
        impl_->failed = true;
        impl_->ready = false;
        return;

    case recording::playback::status::Ready:
        break;
    }

    if (!impl_->started) {
        impl_->start();
    }

    if (impl_->failed) {
        return;
    }

    if (!impl_->ready) {
        impl_->await_first_scene();
        return;
    }

    const double dt = impl_->frame_delta();

    impl_->advance_scene_fade(dt);
    impl_->advance_camera(dt);

    menu_background_subtitle_helpers::advance_menu_subtitle(
        impl_->subtitle, *impl_->playback, dt);
}

void menu_background::draw(engine::ui::frame &frame) {
    frame.surfaces().draw().fill(frame.metrics().viewport(),
                                 engine::ui::theme::backdrop);

    const play::room &state = impl_->playback->room();
    const std::optional<int> scene = impl_->watched_scene();
    core::game &game = *impl_->game;
    menu_stage_images &images = impl_->stage;

    const auto draw_background = [&] {
        const std::string_view path = state.scene_image(scene);

        if (path.empty()) {
            images.background = {};
            images.background_path.clear();

            frame.surfaces().draw().fill(frame.metrics().viewport(),
                                         play_stage_fill);

            return;
        }

        if (images.background_path != path) {
            images.background_path.assign(path);
        }

        if (!game.editors_ui().resolve_stage_image(images.background_path,
                                                   images.background)) {
            frame.surfaces().draw().fill(frame.metrics().viewport(),
                                         play_stage_fill);

            return;
        }

        stage_sprite_layout_helpers::draw_stage_background(
            &frame.surfaces().draw(), frame.metrics().viewport(),
            images.background);
    };

    const auto draw_sprites = [&] {
        for (const play::player &member : state.players) {
            if (member.info.in_game == 0 ||
                member.alpha <= sprite_minimum_opacity) {
                continue;
            }

            std::array<stage_image, 2> &slots = images.sprites[member.info.id];

            const std::uint32_t current = play::current_expression(member);

            const std::uint32_t earlier =
                member.previous_expression.value_or(current);

            game.editors_ui().resolve_stage_image(
                play::expression_path(member, current), slots.at(0));

            const bool has_previous = member.previous_expression.has_value() &&
                                      member.expression_fade < 1.0F;

            if (has_previous) {
                game.editors_ui().resolve_stage_image(
                    play::expression_path(member, earlier), slots.at(1));
            }

            // The earlier expression is the same character's, so one command
            // blends the two pixel by pixel: wherever both pictures are opaque
            // the sprite stays opaque and only the features that changed move.
            stage_sprite_layout_helpers::stage_sprite_change(
                &frame.surfaces().draw(), frame.metrics().viewport(),
                make_sprite_pair({
                    .previous = has_previous ? &slots.at(1) : nullptr,
                    .current = &slots.at(0),
                    .paint = {.center_x = member.x, .opacity = member.alpha},
                    .previous_humanoid =
                        play::expression_humanoid(member, earlier),
                    .current_humanoid =
                        play::expression_humanoid(member, current),
                    .fade = member.expression_fade,
                }));
        }
    };

    draw_background();
    draw_sprites();

    menu_background_stage_helpers::draw_menu_stage_mask(
        frame, impl_->scene_fade_alpha);
}

bool menu_background::ready() const { return impl_->ready; }

bool menu_background::failed() const { return impl_->failed; }

bool menu_background::ended() const {
    if (impl_->playback->state() == recording::playback::status::Loading) {
        return false;
    }

    return impl_->playback->position() >= impl_->playback->duration();
}

const std::string &menu_background::directory() const {
    return impl_->directory;
}

const menu_subtitle &menu_background::subtitle() const {
    return impl_->subtitle;
}
} // namespace manotete::game::ui
