#ifndef MANO_GAME_NET_BOT_BRAIN_H
#define MANO_GAME_NET_BOT_BRAIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/online/chat_types.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/item/item_types.h"
#include "manotete/game/net/bot_brain_types.h"

/// @return The fixed English word naming `gender` in bot prompts.
const char *mano_bot_gender_word(mano_gender_kind_t gender);

/// @return malloc'ed "Name (gender word)" label; caller frees.
char *mano_bot_present_label(const char *name, size_t name_size,
                             mano_gender_kind_t gender);

/// @return malloc'ed "#<id> <name> - <description>" item label; caller frees.
char *mano_bot_item_label(const mano_item_definition_t *entry);

/// @return malloc'ed standing system prompt; caller frees. `background` may
/// be NULL with `background_size == 0`.
char *mano_bot_system_prompt(const char *character_name,
                             size_t character_name_size, const char *persona,
                             size_t persona_size, mano_gender_kind_t gender,
                             const char *background, size_t background_size);

/// @return malloc'ed per-round situational prompt; caller frees.
char *mano_bot_situational_prompt(const mano_bot_situation_t *situation);

/// @return malloc'ed "Speaker: text" heard line; caller frees.
char *mano_bot_heard_text(const char *speaker, size_t speaker_size,
                          const char *text, size_t text_size);

/// @return A malloc'ed array of tool descriptors owning all of their texts;
/// release it with `mano_bot_tools_destroy`. `out_count` receives the count.
mano_chat_tool_t *mano_bot_tools(bool can_move, const char *const *expressions,
                                 size_t expression_count, bool tone_available,
                                 const char *const *presets,
                                 size_t preset_count, size_t *out_count);

/// Releases the tool descriptors returned by `mano_bot_tools`.
void mano_bot_tools_destroy(mano_chat_tool_t *tools, size_t count);

/// @return malloc'ed string argument of `name` inside JSON `arguments`, or
/// NULL.
char *mano_bot_tool_argument(const char *arguments, size_t arguments_size,
                             const char *name, size_t name_size);

/// @return True and sets `*out` for a positive integer argument of `name`.
bool mano_bot_tool_uint_argument(const char *arguments, size_t arguments_size,
                                 const char *name, size_t name_size,
                                 uint32_t *out);

mano_tts_tone_t mano_bot_tone_from_token(const char *token, size_t token_size);
const char *mano_bot_tone_token(mano_tts_tone_t tone);

/// Turns tool calls of one reply into room actions.
mano_bot_action_t
mano_bot_apply_tool_calls(const mano_chat_tool_call_list_t *calls,
                          const mano_map_t *map, int32_t scene,
                          const mano_bot_repertoire_t *repertoire);

mano_bot_content_cleaning_t mano_bot_sanitize_content(const char *content,
                                                      size_t content_size);

bool mano_bot_text_valid_utf8(const char *text, size_t size);

/// @return Longest leading whole-code-point UTF-8 prefix no longer than limit.
size_t mano_bot_utf8_prefix(const char *text, size_t size, size_t limit);

/// @return Length of the clipped spoken text, bounded by the chat wire field.
size_t mano_bot_spoken_text(const char *text, size_t size);

/// @return Shortest scene path from `from` to `to` (excluding `from`), plus its
/// count in `*out_count`; caller frees the returned array.
int32_t *mano_bot_path_to_scene(const mano_map_t *map, int32_t from, int32_t to,
                                size_t *out_count);

uint32_t mano_bot_thinking_budget(const char *model, size_t model_size);

bool mano_bot_media_needs_resolve(const char *path, size_t path_size,
                                  const char *rel, size_t rel_size);

bool mano_bot_context_needs_compression(uint32_t prompt_tokens);

/// @return malloc'ed plaintext transcript of `messages`, caller frees.
char *mano_bot_transcript_text(const mano_chat_message_t *messages,
                               size_t count);

/// Builds two messages of the summarization call (system + transcript) into
/// `out`; `out[1].content` is malloc'ed and freed by the caller.
/// @return The number of messages written.
size_t mano_bot_compression_messages(const mano_chat_message_t *transcript,
                                     size_t count, mano_chat_message_t *out);

/// @return The wire role name of an owned transcript message role.
const char *mano_bot_role_text(uint8_t role);

#endif // MANO_GAME_NET_BOT_BRAIN_H
