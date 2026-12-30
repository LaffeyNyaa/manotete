#ifndef MANO_GAME_NET_BOT_BRAIN_TYPES_H
#define MANO_GAME_NET_BOT_BRAIN_TYPES_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/online/chat_types.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/item/item_types.h"

/// How many bytes of UTF-8 one bot memo may hold.
#define MANO_BOT_MEMO_BYTES 4000U

/// Role of one owned message in a bot's provider transcript.
typedef enum mano_bot_role {
    MANO_BOT_ROLE_SYSTEM = 0,
    MANO_BOT_ROLE_USER,
    MANO_BOT_ROLE_ASSISTANT,
    MANO_BOT_ROLE_TOOL,
} mano_bot_role_t;

/// One owned message of a bot's provider transcript.
typedef struct mano_bot_message {
    uint8_t role;
    char *content;
    char *tool_call_id;
    mano_chat_tool_call_list_t tool_calls;
} mano_bot_message_t;

typedef struct mano_bot_message_list {
    mano_bot_message_t *items;
    size_t count;
    size_t capacity;
} mano_bot_message_list_t;

/// The completion slot one bot model call writes from a worker thread. The
/// worker fills every field before marking `done`, and no other field is read
/// until `done` is true.
typedef struct mano_bot_call_result {
    atomic_int refs;
    atomic_bool done;
    bool compression;
    bool failed;
    char *error;
    mano_chat_completion_t result;
} mano_bot_call_result_t;

/// What one tool call outcome was. The English text goes to the model while
/// the admin window renders the same outcome in its own language.
typedef enum mano_bot_tool_result_kind {
    MANO_BOT_TOOL_RESULT_MOVED = 0,
    MANO_BOT_TOOL_RESULT_PATH_FOUND,
    MANO_BOT_TOOL_RESULT_PATH_NONE,
    MANO_BOT_TOOL_RESULT_ALREADY_THERE,
    MANO_BOT_TOOL_RESULT_UNKNOWN_SCENE,
    MANO_BOT_TOOL_RESULT_NOT_ADJACENT,
    MANO_BOT_TOOL_RESULT_EXPRESSION_SET,
    MANO_BOT_TOOL_RESULT_UNKNOWN_EXPRESSION,
    MANO_BOT_TOOL_RESULT_NOTHING,
    MANO_BOT_TOOL_RESULT_UNKNOWN_TOOL,
    MANO_BOT_TOOL_RESULT_TONE_SET,
    MANO_BOT_TOOL_RESULT_TONE_CLEARED,
    MANO_BOT_TOOL_RESULT_UNKNOWN_TONE,
    MANO_BOT_TOOL_RESULT_PRESET_SPOKEN,
    MANO_BOT_TOOL_RESULT_PRESET_REPLACED,
    MANO_BOT_TOOL_RESULT_UNKNOWN_PRESET,
    MANO_BOT_TOOL_RESULT_MEMO_SET,
    MANO_BOT_TOOL_RESULT_MEMO_TRUNCATED,
    MANO_BOT_TOOL_RESULT_MEMO_CLEARED,
    MANO_BOT_TOOL_RESULT_ITEM_SEARCH,
    MANO_BOT_TOOL_RESULT_ITEM_SHOW,
    MANO_BOT_TOOL_RESULT_ITEM_GIVE,
    MANO_BOT_TOOL_RESULT_ITEM_DROP,
    MANO_BOT_TOOL_RESULT_ITEM_INVALID_ID,
    MANO_BOT_TOOL_RESULT_ITEM_TARGET_MISSING,
    MANO_BOT_TOOL_RESULT_ITEM_FOUND,
    MANO_BOT_TOOL_RESULT_ITEM_NOTHING_FOUND,
    MANO_BOT_TOOL_RESULT_ITEM_SHOWN,
    MANO_BOT_TOOL_RESULT_ITEM_GIVEN,
    MANO_BOT_TOOL_RESULT_ITEM_DROPPED,
    MANO_BOT_TOOL_RESULT_ITEM_NOT_FOUND,
    MANO_BOT_TOOL_RESULT_ITEM_NOT_HELD,
    MANO_BOT_TOOL_RESULT_ITEM_TARGET_NOT_FOUND,
    MANO_BOT_TOOL_RESULT_ITEM_TARGET_SELF,
    MANO_BOT_TOOL_RESULT_ITEM_FAILED,
    MANO_BOT_TOOL_RESULT_ITEM_COOLDOWN,
} mano_bot_tool_result_kind_t;

/// One string result vector, owned by a bot action.
typedef struct mano_bot_string_list {
    char **items;
    size_t count;
    size_t capacity;
} mano_bot_string_list_t;

typedef struct mano_bot_result_kind_list {
    mano_bot_tool_result_kind_t *items;
    size_t count;
    size_t capacity;
} mano_bot_result_kind_list_t;

/// One item tool call the room executes against authoritative item state.
typedef struct mano_bot_item_call {
    mano_item_action_kind_t kind;
    uint32_t item;
    char *target;
    size_t result_index;
} mano_bot_item_call_t;

typedef struct mano_bot_item_call_list {
    mano_bot_item_call_t *items;
    size_t count;
    size_t capacity;
} mano_bot_item_call_list_t;

/// What one model reply asks the room to do; all text members are owned.
typedef struct mano_bot_action {
    bool speak;
    char *speech;
    bool move;
    int32_t scene;
    bool expression;
    uint32_t expression_index;
    bool tone_set;
    mano_tts_tone_t tone;
    bool noop;
    bool preset;
    size_t preset_index;
    bool memo_set;
    char *memo;
    mano_bot_string_list_t results;
    mano_bot_result_kind_list_t result_kinds;
    mano_bot_string_list_t result_params;
    mano_bot_string_list_t result_targets;
    mano_bot_item_call_list_t item_calls;
} mano_bot_action_t;

/// One assistant body once its leaked reasoning was removed.
typedef struct mano_bot_content_cleaning {
    char *text;
    bool stripped;
} mano_bot_content_cleaning_t;

/// The pre-authored lines one character owns.
typedef struct mano_bot_repertoire {
    mano_bot_string_list_t expressions;
    mano_bot_string_list_t presets;
} mano_bot_repertoire_t;

/// What a bot sees of the room and itself for one situational prompt line.
typedef struct mano_bot_situation {
    char *scene_name;
    mano_bot_string_list_t present_names;
    mano_bot_string_list_t adjacent_names;
    bool nearby_listeners;
    char *expression;
    char *tone;
    mano_bot_string_list_t held_items;
    mano_bot_string_list_t floor_items;
    char *memo;
} mano_bot_situation_t;

/// Releases strings and lists owned by a call result.
void mano_bot_call_result_destroy(mano_bot_call_result_t *result);

/// Releases strings and lists owned by a bot action.
void mano_bot_action_destroy(mano_bot_action_t *action);

/// Releases owned strings and lists of a repertoire.
void mano_bot_repertoire_destroy(mano_bot_repertoire_t *repertoire);

/// Releases owned strings and lists of a situation.
void mano_bot_situation_destroy(mano_bot_situation_t *situation);

/// Releases a content cleaning result.
void mano_bot_content_cleaning_destroy(mano_bot_content_cleaning_t *cleaning);

/// Releases every message and the item array of `list`.
void mano_bot_message_list_destroy(mano_bot_message_list_t *list);

/// Appends a copy of one message; `tool_call_id` may be NULL.
/// @return Whether the message was appended.
bool mano_bot_message_list_push(mano_bot_message_list_t *list,
                                mano_bot_role_t role, const char *content,
                                size_t content_size, const char *tool_call_id,
                                size_t tool_call_id_size);

/// Appends a copy of one assistant message carrying `calls`.
/// @return Whether the message was appended.
bool mano_bot_message_list_push_calls(mano_bot_message_list_t *list,
                                      const char *content, size_t content_size,
                                      const mano_chat_tool_call_t *calls,
                                      size_t call_count);

#endif // MANO_GAME_NET_BOT_BRAIN_TYPES_H
