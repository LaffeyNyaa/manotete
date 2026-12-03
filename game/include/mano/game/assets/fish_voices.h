#pragma once

#include <array>
#include <string_view>

#include "mano/engine/i18n/locale.h"

namespace mano::game::assets {

/** A voice reference only; choosing it never changes the character's identity.
 */
struct fish_voice_preset {
    std::string_view label_key;
    std::string_view reference_id;
};

inline constexpr std::array<fish_voice_preset, 17> fish_voice_presets = {{
    {engine::i18n::key::fishVoiceAlisa, "9f5d17456791478bb8da6d5976f2f932"},
    {engine::i18n::key::fishVoiceAnan, "862525d60fea42ef87da137b17381ee4"},
    {engine::i18n::key::fishVoiceCoco, "fd875e31ae0b419fab5eda55a16ab93a"},
    {engine::i18n::key::fishVoiceEma, "5ecf4a63e1cc40a59efd9ad5d78f995a"},
    {engine::i18n::key::fishVoiceHanna, "62561a7307434509966fabf5ca4e0cbf"},
    {engine::i18n::key::fishVoiceHiro, "0bc6cf3d829549a9ab452ff3f162656c"},
    {engine::i18n::key::fishVoiceLeia, "dbe81700f9a3409c86717b732a5aac34"},
    {engine::i18n::key::fishVoiceMargo, "b2f729cbc828429883e430aa87157d82"},
    {engine::i18n::key::fishVoiceMeruru, "a11e16ae55a74d1090f8d8a2c2f0fe13"},
    {engine::i18n::key::fishVoiceMiria, "eaf17543a2b3469fb489f74d684a19b0"},
    {engine::i18n::key::fishVoiceNanoka, "6dde9221d04e42a6898e889b3bf79a85"},
    {engine::i18n::key::fishVoiceNoah, "12092e7eba1646fbb3b61c7611a182e1"},
    {engine::i18n::key::fishVoiceSherry, "8ecd6ecab9be497a982cb455e2e920b1"},
    {engine::i18n::key::fishVoiceWarden, "f16db7bbf3424f458702062d15ccb954"},
    {engine::i18n::key::fishVoiceEiko, "5fedbb3ce43146059867d4be9e0cec11"},
    {engine::i18n::key::fishVoiceYuki, "9074647b861c462f851771204486c45a"},
    {engine::i18n::key::fishVoiceHonoka, "8645bf43c5f540bcb870b4b7bc0d7dff"},
}};

} // namespace mano::game::assets
