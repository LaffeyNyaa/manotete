#include "mano/game/ui/menu_background.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "mano/engine/core/anim.h"
#include "mano/engine/gpu/renderer.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/context.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"

#include "mano/game/assets/cache.h"
#include "mano/game/core/state.h"
#include "mano/game/play/room.h"
#include "mano/game/play/rules.h"
#include "mano/game/recording/playback.h"
#include "mano/game/ui/state.h"

#include "menu_scene_choice.h"
#include "play_shared.h"

namespace mano::game::ui {

namespace {

namespace key = engine::i18n::key;

using engine::gpu::texture_id;
using engine::gpu::texture_none;
using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::image_style;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;

constexpr float sprite_scale = 1.8f;
constexpr float sprite_top_gap = 0.08f;
constexpr float sprite_minimum_opacity = 0.002f;

constexpr color sprite_tint{255, 255, 255, 255};

/** The backdrop never starts inside the last stretch of a recording, or it
    would pick another recording just as the menu settles. */
constexpr double start_margin_seconds = 30.0;

/** How long the backdrop watches one scene before it switches. */
constexpr double camera_interval_seconds = 5.0;

/** The watched-scene switch fades through black over the same duration as the
    played game's scene transition. */
constexpr float scene_fade_seconds = 0.35f;

/** Silence that has to follow an audible voice before the camera may leave the
    scene, so a line is never cut in the middle. */
constexpr double camera_voice_pause_seconds = 5.0;

/** How long a text-only line stays the focus of the camera after it appeared;
    aligned with the subtitle so the text is gone before the scene changes. */
constexpr double camera_text_pause_ms = 7000.0;

constexpr float subtitle_fade_in_seconds = 0.25f;
constexpr float subtitle_fade_out_seconds = 0.3f;

/** A text-only line has no audio end to follow, so it keeps the subtitle up for
    a fixed reading time; a voiced line whose clip never arrives falls back to
    the same time instead of staying up forever. */
constexpr double subtitle_text_hold_ms = 6500.0;

constexpr float subtitle_width_share = 0.72f;
constexpr float subtitle_bottom_margin = 56.0f;
constexpr int subtitle_text_size = 24;

/** The shadow fades with the subtitle but stays dimmer than the text, so it
    reads as depth instead of a second line. */
constexpr float subtitle_shadow_alpha_share = 0.65f;

constexpr float text_shadow_offset = 1.0f;

/** Resolves the image into `image`, asking the GPU for its size only when the
    texture changed; reports whether the image can be drawn. */
bool resolve_image(core::state &game, const std::string &path,
                   stage_image &image) {
    if (path.empty() || game.assets == nullptr || game.gpu == nullptr) {
        image = {};
        return false;
    }

    const texture_id texture = game.assets->texture(path);

    if (texture == texture_none) {
        image = {};
        return false;
    }

    if (image.texture == texture) {
        return image.width > 0.0f && image.height > 0.0f;
    }

    const std::pair<int, int> size = game.gpu->texture_size(texture);

    if (size.first <= 0 || size.second <= 0) {
        image = {};
        return false;
    }

    image = {texture, static_cast<float>(size.first),
             static_cast<float>(size.second)};

    return true;
}

/** Formats the localized speaker and line; translating here keeps the raw key
    out of printf, which would print the identifier itself. */
std::string format_subtitle(const std::string &name, const std::string &text) {
    const std::string_view format =
        engine::i18n::tr(key::menuBackgroundSubtitle);

    std::string line(format.size() + name.size() + text.size() + 1, '\0');

    std::snprintf(line.data(), line.size(), format.data(), name.c_str(),
                  text.c_str());

    line.resize(std::strlen(line.c_str()));

    return line;
}

/** Paints the black offset copy that shadows the line drawn after it, so the
    subtitle stays readable over bright footage. The copy reuses the caller's
    box and style, so wrapping and measurement match the line exactly, and the
    caller passes the line's own opacity in so both fade together. */
void draw_text_shadow(frame_state &frame, std::string_view text,
                      const rect &box, const text_style &style, float alpha) {
    text_style shadow = style;
    shadow.tint = engine::ui::theme::backdrop.scaled_alpha(alpha);

    const rect offset{box.x + text_shadow_offset, box.y + text_shadow_offset,
                      box.w, box.h};

    frame.text->draw(*frame.draw, text, offset, shadow);
}

} // namespace

struct menu_background::impl {
    enum class subtitle_phase { Hidden, FadeIn, Hold, FadeOut };

    /** The black mask one watched-scene switch fades through, matching the
        played game's scene transition: fade out, switch at full black, fade
        in. */
    enum class scene_fade_phase { None, Out, Black, In };

    core::state *game = nullptr;
    std::string directory;
    std::unique_ptr<recording::playback> playback;
    std::mt19937 random{std::random_device{}()};

    bool started = false;
    bool ready = false;
    bool failed = false;

    /** Set once the first watched scene was picked on the settled seek. */
    bool scene_picked = false;

    double camera_elapsed = 0.0;
    double camera_interval = camera_interval_seconds;
    std::uint64_t switch_ms = 0;
    bool voice_wait = false;
    double no_voice_elapsed = 0.0;

    scene_fade_phase scene_fade = scene_fade_phase::None;
    float scene_fade_alpha = 0.0f;
    int pending_scene = -1;

    subtitle_phase subtitle = subtitle_phase::Hidden;
    float subtitle_alpha = 0.0f;
    bool subtitle_shown = false;
    bool subtitle_voiced = false;
    bool subtitle_voice_seen = false;
    std::uint64_t subtitle_dialog_ms = 0;

    /** The playhead the watched recording jumped to: an utterance older than it
        was spoken before the backdrop started watching and must not be shown,
        unless its voice still sounds past that point. */
    std::uint64_t subtitle_floor_ms = 0;

    int subtitle_scene = -1;
    std::string subtitle_line;

    std::string background_path;
    stage_image background;
    std::unordered_map<std::uint32_t, stage_image> sprite_images;

    double random_between(double low, double high) {
        std::uniform_real_distribution<double> distribution(low, high);
        return distribution(random);
    }

    std::uint64_t position_ms() const {
        return static_cast<std::uint64_t>(playback->position() * 1000.0);
    }

    /** The scene the camera should watch next, ranked by `scene_tier`; -1
        keeps the camera where it is when the map has no other scene. */
    int choose_camera_scene(int current) {
        return choose_scene(playback->room(), current, speaking_scene(),
                            random);
    }

    /** The scene whose utterance the backdrop is hearing now, -1 while nobody
        speaks: only the line on screen is latched with the scene it came from,
        and the played scene may be a neighbour of the scene being watched. */
    int speaking_scene() const {
        if (subtitle == subtitle_phase::Hidden ||
            subtitle == subtitle_phase::FadeOut) {
            return -1;
        }

        return subtitle_scene;
    }

    /** The scene a freshly heard utterance came from: the standing group
        latched the speaker's scene with the line, and the last history entry
        still names the speaker when it left that group already. */
    int dialog_scene(const play::room &state) const {
        if (state.shown.active && state.shown.scene >= 0) {
            return static_cast<int>(state.shown.scene);
        }

        if (!state.history.empty()) {
            const play::player *speaker =
                state.player_by_id(state.history.back().speaker);

            if (speaker != nullptr) {
                return static_cast<int>(speaker->info.scene);
            }
        }

        return static_cast<int>(state.current_scene());
    }

    void hide_subtitle() {
        subtitle = subtitle_phase::Hidden;
        subtitle_alpha = 0.0f;
        subtitle_shown = false;
        subtitle_voiced = false;
        subtitle_voice_seen = false;
        subtitle_scene = -1;
    }

    /** Seeks to a random point and resets the watched-scene timer; the scene
        itself is picked once that seek settled, and the menu stays black until
        playback reports the re-derived state. A recording shorter than the
        start margin would end before it shows anything, so it is reported as
        failed and the rotation moves on. */
    void start() {
        started = true;

        if (playback->duration() <= start_margin_seconds) {
            failed = true;
            return;
        }

        const double latest =
            std::max(0.0, playback->duration() - start_margin_seconds);

        const double seek_seconds = random_between(0.0, latest);

        playback->set_paused(false);
        playback->seek(seek_seconds);

        switch_ms = static_cast<std::uint64_t>(seek_seconds * 1000.0);
        subtitle_floor_ms = switch_ms;
        camera_elapsed = 0.0;

        camera_interval = camera_interval_seconds;

        voice_wait = false;
        no_voice_elapsed = 0.0;
        hide_subtitle();
    }

    /** Picks the first watched scene on the room the seek settled on, so the
        tier order judges who stands where at the seek point rather than at the
        start of the recording, then waits for that derive and for the textures
        of the chosen scene before the menu may fade in. */
    void await_first_scene() {
        if (playback->busy()) {
            return;
        }

        if (!scene_picked) {
            scene_picked = true;

            const int scene = choose_camera_scene(-1);

            if (scene >= 0) {
                playback->set_camera_scene(scene);
            }
        }

        prefetch_watched_resources();

        if (!playback->busy() && watched_resources_ready()) {
            ready = true;
        }
    }

    bool text_pause_pending() const {
        const play::room &state = playback->room();

        if (!state.dialog_active || state.dialog_voice) {
            return false;
        }

        const std::uint64_t dialog_ms = playback->dialog_time_ms();

        if (dialog_ms < switch_ms) {
            return false;
        }

        const double elapsed_ms =
            playback->position() * 1000.0 - static_cast<double>(dialog_ms);

        return elapsed_ms < camera_text_pause_ms;
    }

    /** Leaves the watched scene without touching the subtitle: the line belongs
        to the utterance, not to the scene, so it keeps fading on its own
        schedule while the mask hides the change of stage underneath. */
    void switch_camera() {
        if (scene_fade != scene_fade_phase::None) {
            return;
        }

        const int current = playback->camera_scene();
        const int next = choose_camera_scene(current);

        camera_elapsed = 0.0;

        camera_interval = camera_interval_seconds;

        voice_wait = false;
        no_voice_elapsed = 0.0;

        if (next < 0 || next == current) {
            return;
        }

        pending_scene = next;
        scene_fade = scene_fade_phase::Out;
        scene_fade_alpha = 0.0f;
    }

    /** Fades the watched scene out, switches it at full black once the playback
        prepared the new state, and fades it back in. */
    void advance_scene_fade(double dt) {
        const float step = static_cast<float>(dt) / scene_fade_seconds;

        switch (scene_fade) {
        case scene_fade_phase::None:
            break;

        case scene_fade_phase::Out:
            scene_fade_alpha = std::min(1.0f, scene_fade_alpha + step);

            if (scene_fade_alpha >= 1.0f) {
                scene_fade_alpha = 1.0f;
                scene_fade = scene_fade_phase::Black;

                switch_ms = position_ms();

                if (pending_scene >= 0) {
                    playback->set_camera_scene(pending_scene);
                    pending_scene = -1;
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
            scene_fade_alpha = std::max(0.0f, scene_fade_alpha - step);

            if (scene_fade_alpha <= 0.0f) {
                scene_fade_alpha = 0.0f;
                scene_fade = scene_fade_phase::None;
            }

            break;
        }
    }

    /** Leaves the watched scene on a timer, but never while a voice is audible,
        while a text-only line is still fresh or in the five seconds after a
        voice. */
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

    /** Latches a newly heard utterance and fades the line in, holds it for as
        long as its voice or its reading time lasts and fades it out. A switch
        of the watched scene neither hides the line nor restarts its timer, and
        a scene the camera arrives in only replaces it with an utterance that
        is newer than the one on screen. */
    void advance_subtitle(double dt) {
        const play::room &state = playback->room();
        const std::uint64_t dialog_ms = playback->dialog_time_ms();

        const bool heard =
            dialog_ms >= subtitle_floor_ms || playback->voice_active();

        const bool fresh =
            state.dialog_active && !state.dialog_text.empty() && heard;

        if (fresh && (!subtitle_shown || dialog_ms > subtitle_dialog_ms)) {
            subtitle_shown = true;
            subtitle_voiced = state.dialog_voice;
            subtitle_dialog_ms = dialog_ms;
            subtitle_voice_seen = false;
            subtitle_scene = dialog_scene(state);

            subtitle_line =
                format_subtitle(state.dialog_speaker_name, state.dialog_text);

            subtitle_alpha = 0.0f;
            subtitle = subtitle_phase::FadeIn;
        }

        const bool voice = playback->voice_active();

        if (voice) {
            subtitle_voice_seen = true;
        }

        switch (subtitle) {
        case subtitle_phase::Hidden:
            break;

        case subtitle_phase::FadeIn:
            subtitle_alpha = engine::core::approach(
                subtitle_alpha, 1.0f, static_cast<float>(dt),
                1.0f / subtitle_fade_in_seconds);

            if (subtitle_alpha >= 1.0f) {
                subtitle_alpha = 1.0f;
                subtitle = subtitle_phase::Hold;
            }

            break;

        case subtitle_phase::Hold: {
            const double elapsed_ms = playback->position() * 1000.0 -
                                      static_cast<double>(subtitle_dialog_ms);

            const bool reading =
                (subtitle_voiced ? !subtitle_voice_seen : true) &&
                elapsed_ms < subtitle_text_hold_ms;

            if (!voice && !reading) {
                subtitle = subtitle_phase::FadeOut;
            }

            break;
        }

        case subtitle_phase::FadeOut:
            subtitle_alpha = engine::core::approach(
                subtitle_alpha, 0.0f, static_cast<float>(dt),
                1.0f / subtitle_fade_out_seconds);

            if (subtitle_alpha <= 0.0f) {
                subtitle_alpha = 0.0f;
                subtitle = subtitle_phase::Hidden;
            }

            break;
        }
    }

    double frame_delta() const {
        if (game == nullptr || game->ui == nullptr) {
            return 0.0;
        }

        return static_cast<double>(game->ui->frame().dt);
    }

    /** Starts loading every texture the watched scene draws, so
        `watched_resources_ready` can wait for the cache to settle them. */
    void prefetch_watched_resources() {
        if (game->assets == nullptr) {
            return;
        }

        const play::room &state = playback->room();

        int scene = state.current_scene();

        if (scene < 0) {
            scene = playback->camera_scene();
        }

        const char *image = scene >= 0 ? state.scene_image(scene) : nullptr;

        if (image != nullptr && image[0] != '\0') {
            game->assets->prefetch(image);
        }

        for (const play::player &member : state.players) {
            if (member.info.in_game == 0 || member.info.scene != scene ||
                member.alpha <= sprite_minimum_opacity) {
                continue;
            }

            const std::string &path =
                play::expression_path(member, play::current_expression(member));

            if (!path.empty()) {
                game->assets->prefetch(path);
            }
        }
    }

    /** The menu only fades in once the background and the sprites of the
        watched scene are on the GPU; `settled` also accepts a permanently
        failed asset so a broken image cannot hold the menu black forever. */
    bool watched_resources_ready() const {
        if (game->assets == nullptr) {
            return true;
        }

        const play::room &state = playback->room();

        int scene = state.current_scene();

        if (scene < 0) {
            scene = playback->camera_scene();
        }

        const char *image = scene >= 0 ? state.scene_image(scene) : nullptr;

        if (image != nullptr && image[0] != '\0' &&
            !game->assets->settled(image)) {
            return false;
        }

        for (const play::player &member : state.players) {
            if (member.info.in_game == 0 || member.info.scene != scene ||
                member.alpha <= sprite_minimum_opacity) {
                continue;
            }

            const std::string &path =
                play::expression_path(member, play::current_expression(member));

            if (!path.empty() && !game->assets->settled(path)) {
                return false;
            }
        }

        return true;
    }

    void draw_background(frame_state &frame, const play::room &state,
                         int scene) {
        const char *path = state.scene_image(scene);

        if (path == nullptr || path[0] == '\0') {
            background = {};
            background_path.clear();
            frame.draw->fill(frame.viewport, play_stage_fill);
            return;
        }

        if (background_path != path) {
            background_path.assign(path);
        }

        if (!resolve_image(*game, background_path, background)) {
            frame.draw->fill(frame.viewport, play_stage_fill);
            return;
        }

        image_style style;
        style.cover = true;

        frame.draw->image(background.texture, frame.viewport, style,
                          background.width / background.height);
    }

    void draw_sprites(frame_state &frame, const play::room &state, int scene) {
        for (const play::player &member : state.players) {
            if (member.info.in_game == 0 || member.info.scene != scene ||
                member.alpha <= sprite_minimum_opacity) {
                continue;
            }

            const std::string &path =
                play::expression_path(member, play::current_expression(member));

            stage_image &sprite = sprite_images[member.info.id];

            if (!resolve_image(*game, path, sprite)) {
                continue;
            }

            const float height = frame.viewport.h * sprite_scale;
            const float width = height * sprite.width / sprite.height;

            const rect box{frame.viewport.w * member.x - width * 0.5f,
                           frame.viewport.h * sprite_top_gap, width, height};

            image_style style;
            style.tint = sprite_tint.scaled_alpha(member.alpha);
            style.cover = false;

            frame.draw->image(sprite.texture, box, style, 0.0f);
        }
    }

    void draw_subtitle(frame_state &frame) {
        if (subtitle == subtitle_phase::Hidden || subtitle_alpha <= 0.0f ||
            subtitle_line.empty()) {
            return;
        }

        text_style style;
        style.size = subtitle_text_size;
        style.tint = engine::ui::theme::body_text.scaled_alpha(subtitle_alpha);
        style.align = text_align::Center;
        style.wrap = true;

        const float width = frame.viewport.w * subtitle_width_share;

        const float height =
            frame.text->measure_height(subtitle_line, style, width);

        const rect box{frame.viewport.center_x() - width * 0.5f,
                       frame.viewport.bottom() - subtitle_bottom_margin -
                           height,
                       width, height};

        draw_text_shadow(frame, subtitle_line, box, style,
                         subtitle_alpha * subtitle_shadow_alpha_share);

        frame.text->draw(*frame.draw, subtitle_line, box, style);
    }

    /** Covers the background and its sprites; the subtitle is drawn after this
        mask so a scene switch never blacks out a line the audience is
        reading. */
    void draw_scene_fade(frame_state &frame) {
        if (scene_fade == scene_fade_phase::None || scene_fade_alpha <= 0.0f) {
            return;
        }

        frame.draw->fill(
            frame.viewport,
            engine::ui::color{
                0, 0, 0,
                static_cast<std::uint8_t>(
                    std::clamp(scene_fade_alpha, 0.0f, 1.0f) * 255.0f)});
    }
};

menu_background::menu_background(core::state &game, std::string directory)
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
    impl_->advance_subtitle(dt);
}

void menu_background::draw(engine::ui::frame_state &frame) {
    frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

    const play::room &state = impl_->playback->room();

    int scene = state.current_scene();

    if (scene < 0) {
        scene = impl_->playback->camera_scene();
    }

    impl_->draw_background(frame, state, scene);
    impl_->draw_sprites(frame, state, scene);
    impl_->draw_scene_fade(frame);
    impl_->draw_subtitle(frame);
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

} // namespace mano::game::ui
