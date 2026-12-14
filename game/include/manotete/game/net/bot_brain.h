#ifndef MANOTETE_GAME_NET_BOT_BRAIN_H
#define MANOTETE_GAME_NET_BOT_BRAIN_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/online/chat.h"
#include "manotete/game/data/model.h"

namespace manotete::game::net {
/** The completion slot one bot model call writes from a worker thread. The
    brain keeps it behind a shared_ptr the submitted job also captures, so a
    room torn down while a call is in flight can never make the worker write
    into memory somebody freed. The atomic flag is the whole synchronization:
    the worker fills every other field before releasing it and the server
    thread reads nothing before acquiring it, so no lock is needed. */
struct bot_call_result {
    /** Set last by the worker, once every other field is final. */
    std::atomic<bool> done{false};

    /** Whether finishing this call compresses the transcript instead of
        producing a reply the room sees. */
    bool compression = false;

    /** Whether the call failed; `error` names why in that case. */
    bool failed = false;

    std::string error;

    /** The provider's answer, meaningful only when `failed` is false. */
    engine::online::chat_result result;
};

/** The fixed English word a gender is named by in the prompts; the prompt
    language stays English regardless of the room's UI language. */
std::string_view bot_gender_word(data::gender_kind gender);

/** One presence as a prompt line names it: the name with its gender word, so
    the model can address that character correctly. */
std::string bot_present_label(std::string_view name, data::gender_kind gender);

/** The standing instruction of one computer player, embedding the persona and
    the map's background text so every later call shares the same prefix and
    the provider can cache it; an empty background omits that section. */
std::string bot_system_prompt(std::string_view character_name,
                              std::string_view persona,
                              data::gender_kind gender,
                              std::string_view background = {});

/** What a bot sees right now: where it stands and who else shares the scene,
    so a round starts from the room's present state instead of stale memory.
    `present_names` lists the other presences in the scene; `nearby_listeners`
    marks that no listener stands here but synthesized speech will reach people
    in other scenes within earshot, so the prompt never tells the bot it is
    alone while they can hear it. */
std::string
bot_situational_prompt(std::string_view scene_name,
                       const std::vector<std::string> &present_names,
                       bool nearby_listeners = false);

/** One heard utterance as the model reads it: the speaker prefixed to the
    text, so a bot can tell who said what when several people share the
    scene; an unknown speaker leaves the text bare. */
std::string bot_heard_text(std::string_view speaker, std::string_view text);

/** The tools one bot may call this round. The move tool names the scenes
    adjacent to where the bot stands and disappears entirely when it stands
    nowhere with a neighbour, because a tool the model can never satisfy only
    wastes its round; the expression switcher likewise lists the character's
    expressions and disappears when it has none, and the tone tool disappears
    when the room's speech model accepts no tone. */
std::vector<engine::online::chat_tool>
bot_tools(const std::vector<std::string> &adjacent_scenes,
          const std::vector<std::string> &expressions, bool tone_available);

/** The one string argument a tool call carries, or empty when the arguments
    do not hold it; the server uses it to name a call in the window's
    language without re-parsing the model-facing result text. */
std::string bot_tool_argument(std::string_view arguments,
                              std::string_view name);

/** The delivery tone a model-facing `set_delivery_tone` token names, or
    `Default` when the token is empty or not one the tool offers. */
data::tts_tone bot_tone_from_token(std::string_view token);

/** What one tool call outcome was. The English result text goes to the model,
    while the admin window names the same outcome in its own language, so the
    server needs the structured kind and the one value the text was built
    from. */
enum class bot_tool_result_kind : std::uint8_t {
    Moved = 0,
    PathFound,
    PathNone,
    AlreadyThere,
    UnknownScene,
    NotAdjacent,
    ExpressionSet,
    UnknownExpression,
    Nothing,
    UnknownTool,
    ToneSet,
    ToneCleared,
    UnknownTone,
};

/** What one model reply asks the room to do. Tool calls compose — a move and
    an expression switch in one reply both apply — and `results` holds one
    feedback text per call, in call order, for the model to read back;
    `result_kinds` and `result_params` name the same outcome for the window's
    localized rendering, where `result_params` carries the scene, expression or
    tone token the result was about. */
struct bot_action {
    bool speak = false;
    std::string speech;
    bool move = false;
    std::int32_t scene = 0;
    bool expression = false;
    std::uint32_t expression_index = 0;

    /** The sticky delivery tone the reply asked for, `Default` when it asked
        to clear it; `tone_set` marks that a call touched it at all. */
    bool tone_set = false;

    data::tts_tone tone = data::tts_tone::Default;

    bool noop = false;

    std::vector<std::string> results;
    std::vector<bot_tool_result_kind> result_kinds;
    std::vector<std::string> result_params;
};

/** Turns the tool calls of one reply into room actions. Scene names resolve
    against the map the way a peer's move does: folded, so the model's casing
    never matters, and always checked against the scene the bot stood in when
    it replied, which keeps the room's own validation in agreement. Unparsable
    arguments and unknown tools yield a failure result instead of throwing, so
    one broken call cannot waste the whole reply. */
bot_action
bot_apply_tool_calls(const std::vector<engine::online::chat_tool_call> &calls,
                     const data::map &map, std::int32_t scene,
                     const std::vector<std::string> &expressions);

/** The shortest scene path from `from` to `to`, `from` excluded and `to`
    included; empty when the two are the same scene or no route connects
    them. */
std::vector<std::int32_t> bot_path_to_scene(const data::map &map,
                                            std::int32_t from, std::int32_t to);

/** The thinking budget a model accepts; `qwen4-max` rejects an explicit
    budget, so it alone asks for the provider default. */
std::uint32_t bot_thinking_budget(std::string_view model);

/** Whether a reported context occupancy has outgrown the compression
    threshold, so the next call should summarize instead of playing on. */
bool bot_context_needs_compression(const engine::online::chat_usage &usage);

/** Serializes a transcript into the plain lines the summarizer reads, in
    provider order; heard lines already carry their speaker prefix. */
std::string bot_transcript_text(
    const std::vector<engine::online::chat_message> &transcript);

/** The two messages of the summarization call: one system instruction and the
    whole transcript as one user message. */
std::vector<engine::online::chat_message> bot_compression_messages(
    const std::vector<engine::online::chat_message> &transcript);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_BOT_BRAIN_H
