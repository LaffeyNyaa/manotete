#include "manotete/game/ui/play_script_panel.h"

#include <algorithm>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
namespace key = engine::i18n::key;

struct play_script_panel::impl {
    std::shared_ptr<const std::vector<std::string>> script_library_options;
    std::shared_ptr<const std::vector<std::string>> script_teleport_options;
    std::vector<play::script_entry> script_entries;
    std::string script_selected;
    std::string script_add_choice;
    std::string script_playing_name;
    std::string script_counts;
    std::string script_feedback;
    std::uint64_t script_feedback_seen = 0;
    std::string voice_status_text;
    std::string voice_status_next;
    std::optional<int> script_teleport;
    std::uint32_t script_counts_scenes = 0;
    std::uint32_t script_counts_lines = 0;
    float script_refresh_delay = 0.0F;
    fade script{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade script_add{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade script_delete{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade voice_status{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    bool script_open = false;
    bool script_add_open = false;
    bool script_delete_open = false;
    bool script_dropdown_open = false;
    bool script_teleport_dropdown_open = false;
    bool script_entries_valid = false;
    bool script_teleport_built = false;
    bool script_stage_live = false;
    bool script_was_active = false;
    bool voice_status_swapping = false;
};

play_script_panel::play_script_panel() : impl_(std::make_unique<impl>()) {}

play_script_panel::~play_script_panel() = default;

std::shared_ptr<const std::vector<std::string>> &
play_script_panel::script_library_options() {
    return impl_->script_library_options;
}

const std::shared_ptr<const std::vector<std::string>> &
play_script_panel::script_library_options() const {
    return impl_->script_library_options;
}

std::shared_ptr<const std::vector<std::string>> &
play_script_panel::script_teleport_options() {
    return impl_->script_teleport_options;
}

const std::shared_ptr<const std::vector<std::string>> &
play_script_panel::script_teleport_options() const {
    return impl_->script_teleport_options;
}

std::vector<play::script_entry> &play_script_panel::script_entries() {
    return impl_->script_entries;
}

const std::vector<play::script_entry> &
play_script_panel::script_entries() const {
    return impl_->script_entries;
}

std::string &play_script_panel::script_selected() {
    return impl_->script_selected;
}

const std::string &play_script_panel::script_selected() const {
    return impl_->script_selected;
}

std::string &play_script_panel::script_add_choice() {
    return impl_->script_add_choice;
}

const std::string &play_script_panel::script_add_choice() const {
    return impl_->script_add_choice;
}

std::string &play_script_panel::script_playing_name() {
    return impl_->script_playing_name;
}

const std::string &play_script_panel::script_playing_name() const {
    return impl_->script_playing_name;
}

std::string &play_script_panel::script_counts() { return impl_->script_counts; }

const std::string &play_script_panel::script_counts() const {
    return impl_->script_counts;
}

std::string &play_script_panel::script_feedback() {
    return impl_->script_feedback;
}

const std::string &play_script_panel::script_feedback() const {
    return impl_->script_feedback;
}

std::uint64_t &play_script_panel::script_feedback_seen() {
    return impl_->script_feedback_seen;
}

const std::uint64_t &play_script_panel::script_feedback_seen() const {
    return impl_->script_feedback_seen;
}

std::string &play_script_panel::voice_status_text() {
    return impl_->voice_status_text;
}

const std::string &play_script_panel::voice_status_text() const {
    return impl_->voice_status_text;
}

std::string &play_script_panel::voice_status_next() {
    return impl_->voice_status_next;
}

const std::string &play_script_panel::voice_status_next() const {
    return impl_->voice_status_next;
}

std::optional<int> &play_script_panel::script_teleport() {
    return impl_->script_teleport;
}

const std::optional<int> &play_script_panel::script_teleport() const {
    return impl_->script_teleport;
}

std::uint32_t &play_script_panel::script_counts_scenes() {
    return impl_->script_counts_scenes;
}

const std::uint32_t &play_script_panel::script_counts_scenes() const {
    return impl_->script_counts_scenes;
}

std::uint32_t &play_script_panel::script_counts_lines() {
    return impl_->script_counts_lines;
}

const std::uint32_t &play_script_panel::script_counts_lines() const {
    return impl_->script_counts_lines;
}

float &play_script_panel::script_refresh_delay() {
    return impl_->script_refresh_delay;
}

const float &play_script_panel::script_refresh_delay() const {
    return impl_->script_refresh_delay;
}

fade &play_script_panel::script() { return impl_->script; }

const fade &play_script_panel::script() const { return impl_->script; }

fade &play_script_panel::script_add() { return impl_->script_add; }

const fade &play_script_panel::script_add() const { return impl_->script_add; }

fade &play_script_panel::script_delete() { return impl_->script_delete; }

const fade &play_script_panel::script_delete() const {
    return impl_->script_delete;
}

fade &play_script_panel::voice_status() { return impl_->voice_status; }

const fade &play_script_panel::voice_status() const {
    return impl_->voice_status;
}

bool &play_script_panel::script_open() { return impl_->script_open; }

const bool &play_script_panel::script_open() const {
    return impl_->script_open;
}

bool &play_script_panel::script_add_open() { return impl_->script_add_open; }

const bool &play_script_panel::script_add_open() const {
    return impl_->script_add_open;
}

bool &play_script_panel::script_delete_open() {
    return impl_->script_delete_open;
}

const bool &play_script_panel::script_delete_open() const {
    return impl_->script_delete_open;
}

bool &play_script_panel::script_dropdown_open() {
    return impl_->script_dropdown_open;
}

const bool &play_script_panel::script_dropdown_open() const {
    return impl_->script_dropdown_open;
}

bool &play_script_panel::script_teleport_dropdown_open() {
    return impl_->script_teleport_dropdown_open;
}

const bool &play_script_panel::script_teleport_dropdown_open() const {
    return impl_->script_teleport_dropdown_open;
}

bool &play_script_panel::script_entries_valid() {
    return impl_->script_entries_valid;
}

const bool &play_script_panel::script_entries_valid() const {
    return impl_->script_entries_valid;
}

bool &play_script_panel::script_teleport_built() {
    return impl_->script_teleport_built;
}

const bool &play_script_panel::script_teleport_built() const {
    return impl_->script_teleport_built;
}

bool &play_script_panel::script_stage_live() {
    return impl_->script_stage_live;
}

const bool &play_script_panel::script_stage_live() const {
    return impl_->script_stage_live;
}

bool &play_script_panel::script_was_active() {
    return impl_->script_was_active;
}

const bool &play_script_panel::script_was_active() const {
    return impl_->script_was_active;
}

bool &play_script_panel::voice_status_swapping() {
    return impl_->voice_status_swapping;
}

const bool &play_script_panel::voice_status_swapping() const {
    return impl_->voice_status_swapping;
}

namespace {
constexpr float script_refresh_interval = 0.25F;

/// The entry the left list marks as selected, or null while none is.
/// @param entries Caller-owned list of entries to inspect or extend.
/// @param name Borrowed display or entity name; caller keeps ownership.
/// @return Borrowed result, or nullptr when none is available.
const play::script_entry *
selected_script(const std::vector<play::script_entry> &entries,
                std::string_view name) {
    if (name.empty()) {
        return nullptr;
    }

    const auto found =
        std::ranges::find_if(entries, [name](const play::script_entry &entry) {
            return entry.name == name;
        });

    return found == entries.end() ? nullptr : &*found;
}
} // namespace

void play_script_panel::refresh_library_options(play::room_driver &driver) {
    std::vector<std::string> options = driver.script_library();
    const std::vector<play::script_entry> added = driver.script_added();

    std::erase_if(options, [&added](const std::string &name) {
        return std::ranges::any_of(added,
                                   [&name](const play::script_entry &entry) {
                                       return entry.name == name;
                                   });
    });

    if (!script_add_choice().empty() &&
        std::ranges::find(options, script_add_choice()) == options.end()) {
        script_add_choice().clear();
    }

    script_library_options() =
        std::make_shared<const std::vector<std::string>>(std::move(options));
}

void play_script_panel::refresh_teleport_options(play::room_driver &driver) {
    std::vector<std::string> options;

    options.emplace_back(engine::i18n::tr(key::playScriptTeleportNone));

    const std::vector<std::string> scenes = driver.script_teleport_scenes();

    options.insert(options.end(), scenes.begin(), scenes.end());

    script_teleport_options() =
        std::make_shared<const std::vector<std::string>>(std::move(options));

    const int last = static_cast<int>(scenes.size()) - 1;

    if (last < 0) {
        script_teleport() = std::nullopt;
    } else if (script_teleport().value_or(0) > last) {
        script_teleport() = last;
    }

    script_teleport_built() = true;
}

void play_script_panel::refresh_script_entries(
    const play::room_driver &driver) {
    script_entries() = driver.script_added();

    script_playing_name() =
        driver.script_playing() ? driver.script_playing_name() : std::string{};

    // The selection follows the room: a script removed after it was picked
    // must not keep its details, and the first script of an empty selection
    // opens without a click.
    if (selected_script(script_entries(), script_selected()) == nullptr) {
        script_selected().clear();

        if (!script_entries().empty()) {
            script_selected() = script_entries().front().name;
        }
    }

    script_refresh_delay() = script_refresh_interval;
    script_entries_valid() = true;
}
} // namespace manotete::game::ui
