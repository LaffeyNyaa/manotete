#include "mano/game/assets/fish_speech.h"

#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/online/fishaudio.h"

#include "voices_embedded.h"

namespace mano::game::assets {

namespace {

using json = nlohmann::ordered_json;

[[noreturn]] void invalid_preset() {
    throw std::runtime_error(std::string(
        engine::i18n::tr(engine::i18n::key::fishAudioPresetInvalid)));
}

const json &presets() {
    static const json value = [] {
        const json root = json::parse(fish_voice_source(), nullptr, false);

        if (!root.is_object()) {
            invalid_preset();
        }

        for (const json &entry : root) {
            if (!entry.is_object() || !entry.contains("id") ||
                !entry["id"].is_string() || !entry.contains("engine") ||
                !entry["engine"].is_string()) {
                invalid_preset();
            }
        }

        return root;
    }();

    return value;
}

void cue(std::string &out, std::string_view key, const json &value) {
    if (!value.is_string()) {
        invalid_preset();
    }

    const std::string &original = value.get_ref<const std::string &>();

    if (original.empty()) {
        return;
    }

    out += '[';

    if (!key.empty()) {
        out += key;
        out += ": ";
    }

    out += original;
    out += ']';
}

} // namespace

std::string_view fish_voice_source() {
    return {reinterpret_cast<const char *>(voices_json), voices_json_size};
}

fish_speech_plan plan_fish_speech(std::string_view provider,
                                  std::string_view model, std::string_view text,
                                  std::string_view reference_id) {
    fish_speech_plan plan{std::string(model), std::string(text)};

    if (provider != engine::online::fishaudio_provider_id || text.empty()) {
        return plan;
    }

    for (const json &entry : presets()) {
        if (entry["id"].get_ref<const std::string &>() != reference_id) {
            continue;
        }

        plan.model = entry["engine"].get<std::string>();
        std::string directions;

        for (auto field = entry.begin(); field != entry.end(); ++field) {
            if (field.key() == "style" || field.key() == "speech") {
                cue(directions, {}, field.value());
            } else if (field.key() == "first_person" ||
                       field.key() == "laugh") {
                cue(directions, field.key(), field.value());
            } else if (field.key() == "address") {
                if (!field.value().is_object()) {
                    invalid_preset();
                }

                for (auto address = field.value().begin();
                     address != field.value().end(); ++address) {
                    cue(directions, "address." + address.key(),
                        address.value());
                }
            }
        }

        directions += text;
        plan.text = std::move(directions);
        break;
    }

    return plan;
}

} // namespace mano::game::assets
