#ifndef MANOTETE_GAME_NET_BOT_BRAIN_H
#define MANOTETE_GAME_NET_BOT_BRAIN_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/online/chat.h"
#include "manotete/game/data/model.h"
#include "manotete/game/item/item.h"

namespace manotete::game::net {
/// The completion slot one bot model call writes from a worker thread. The
/// brain keeps it behind a shared_ptr the submitted job also captures, so a
/// room torn down while a call is in flight can never make the worker write
/// into memory somebody freed. The atomic flag is the whole synchronization:
/// the worker fills every other field before releasing it and the server
/// thread reads nothing before acquiring it, so no lock is needed.
struct bot_call_result {
    /// Set last by the worker, once every other field is final.
    std::atomic<bool> done{false};

    /// Whether finishing this call compresses the transcript instead of
    /// producing a reply the room sees.
    bool compression = false;

    /// Whether the call failed; `error` names why in that case.
    bool failed = false;

    std::string error;

    /// The provider's answer, meaningful only when `failed` is false.
    engine::online::chat_result result;
};

/// The fixed English word a gender is named by in the prompts; the prompt
/// language stays English regardless of the room's UI language.
std::string_view bot_gender_word(data::gender_kind gender);

/// One presence as a prompt line names it: the name with its gender word, so
/// the model can address that character correctly.
std::string bot_present_label(std::string_view name, data::gender_kind gender);

/// One item as the prompt and tool feedback name it: `#<id> <name>`, followed
/// by ` - <description>` when the item carries one, so the numeric id the tools
/// take, the name and what the item is stay together; a description's line
/// breaks and tabs fold to one space, because the label rides on a single
/// prompt line.
/// @param entry The authoritative item the label names.
/// @return The label naming the item.
/// @throws std::bad_alloc when building the label allocates.
std::string bot_item_label(const item::definition &entry);

/// The standing instruction of one computer player, embedding the persona and
/// the map's background text so every later call shares the same prefix and
/// the provider can cache it; an empty background omits that section.
/// @throws std::bad_alloc when building the prompt allocates.
std::string bot_system_prompt(std::string_view character_name,
                              std::string_view persona,
                              data::gender_kind gender,
                              std::string_view background = {});

/// What a bot sees of the room and of itself right now, bundled so the prompt
/// builder can never be handed two same-typed lists in each other's place:
/// where it stands, who shares the scene, which scenes it may walk to, the
/// expression and the delivery tone it currently carries, and the note it
/// keeps for itself.
struct bot_situation {
    std::string scene_name;

    /// The other presences in the scene, already labelled with their gender.
    std::vector<std::string> present_names;

    /// The scenes adjacent to the one the bot stands in, named in map order;
    /// empty when the bot stands nowhere it could leave.
    std::vector<std::string> adjacent_names;

    /// No listener stands in the scene, but synthesized speech still reaches
    /// people in other scenes within earshot.
    bool nearby_listeners = false;

    /// The expression the character currently shows, empty when it has none.
    std::string expression;

    /// The delivery tone token the bot currently speaks in, empty for the
    /// default tone.
    std::string tone;

    /// Items the bot holds and items lying on the current scene floor, each
    /// formatted as `#<id> <name>`.
    std::vector<std::string> held_items;

    std::vector<std::string> floor_items;

    std::string memo;
};

/// The per-round situational line of one bot: the scene it stands in, who
/// shares it, the scenes it may walk to, the expression and tone it currently
/// carries, the items it holds and those on the current scene floor, and its
/// memo. Everything here is rebuilt each round, so a fact quoted here survives
/// a compression that dropped the entry first recording it. The adjacent
/// scenes and item lists ride on this line rather than on the tool
/// descriptions because the tool list has to stay byte-identical across a move
/// or item change for the provider to keep the prompt prefix it cached; the
/// same holds for the memo, whose note would otherwise rewrite the system
/// prompt.
/// @throws std::bad_alloc when building the prompt allocates.
std::string bot_situational_prompt(const bot_situation &situation);

/// One heard utterance as the model reads it: the speaker prefixed to the
/// text, so a bot can tell who said what when several people share the
/// scene; an unknown speaker leaves the text bare.
/// @throws std::bad_alloc when building the line allocates.
std::string bot_heard_text(std::string_view speaker, std::string_view text);

/// The tools one bot may call this round. `can_move` offers the move tool and
/// disappears when the bot stands nowhere with a neighbour, because a tool the
/// model can never satisfy only wastes its round; the tool's own description
/// is fixed and names no scene, so walking never changes the tool bytes the
/// provider cached, and the adjacent scenes are carried by the situational
/// prompt instead. The expression switcher likewise lists the character's
/// expressions and disappears when it has none, and the tone tool disappears
/// when the room's speech model accepts no tone. `presets` names the
/// character's preset lines and the preset tool disappears with them, since a
/// preset is a recorded line the character owns rather than something the
/// model writes.
/// @throws std::bad_alloc when building the tool list allocates.
std::vector<engine::online::chat_tool>
bot_tools(bool can_move, const std::vector<std::string> &expressions,
          bool tone_available, const std::vector<std::string> &presets = {});

/// The one string argument a tool call carries, or empty when the arguments
/// do not hold it; the server uses it to name a call in the window's
/// language without re-parsing the model-facing result text.
std::string bot_tool_argument(std::string_view arguments,
                              std::string_view name);

/// The positive integer argument a tool call carries, or nothing when the
/// arguments do not hold a positive whole number that fits an item id.
std::optional<std::uint32_t> bot_tool_uint_argument(std::string_view arguments,
                                                    std::string_view name);

/// The delivery tone a model-facing `set_delivery_tone` token names, or
/// `Default` when the token is empty or not one the tool offers.
data::tts_tone bot_tone_from_token(std::string_view token);

/// The tool token that selects `tone`, or empty for the default tone; the
/// situational prompt quotes it back so the model still knows how its next
/// line is delivered once a compression dropped the entry that set it.
std::string_view bot_tone_token(data::tts_tone tone);

/// What one tool call outcome was. The English result text goes to the model,
/// while the admin window names the same outcome in its own language, so the
/// server needs the structured kind and the one value the text was built
/// from.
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
    PresetSpoken,
    PresetReplaced,
    UnknownPreset,
    MemoSet,
    MemoTruncated,
    MemoCleared,
    ItemSearch,
    ItemShow,
    ItemGive,
    ItemDrop,
    ItemInvalidId,
    ItemTargetMissing,
    ItemFound,
    ItemNothingFound,
    ItemShown,
    ItemGiven,
    ItemDropped,
    ItemNotFound,
    ItemNotHeld,
    ItemTargetNotFound,
    ItemTargetSelf,
    ItemFailed,
    ItemCooldown,
};

/// One item tool call the room executes against the authoritative item state.
/// `result_index` addresses the placeholder feedback this call appended, which
/// execution rewrites into the outcome the model and the admin window read.
struct bot_item_call {
    item::action_kind kind = item::action_kind::Show;
    std::uint32_t item = 0;
    std::string target;
    std::size_t result_index = 0;
};

/// What one model reply asks the room to do. Tool calls compose — a move and
/// an expression switch in one reply both apply — and `results` holds one
/// feedback text per call, in call order, for the model to read back;
/// `result_kinds` and `result_params` name the same outcome for the window's
/// localized rendering, where `result_params` carries the scene, expression,
/// tone token or preset name the result was about.
struct bot_action {
    bool speak = false;
    std::string speech;
    bool move = false;
    std::int32_t scene = 0;
    bool expression = false;
    std::uint32_t expression_index = 0;

    /// The sticky delivery tone the reply asked for, `Default` when it asked
    /// to clear it; `tone_set` marks that a call touched it at all.
    bool tone_set = false;

    data::tts_tone tone = data::tts_tone::Default;

    bool noop = false;

    /// The preset the reply asked to speak instead of the text it wrote. The
    /// brain knows only the names, so `preset_index` addresses the character's
    /// own preset list and the server resolves the line and its voice there.
    bool preset = false;

    std::size_t preset_index = 0;

    /// The note the reply asked to keep for itself. `memo_set` marks that a
    /// call touched the memo at all, and `memo` carries the text already
    /// clipped to `bot_memo_bytes`; an empty `memo` means the note is cleared.
    bool memo_set = false;

    std::string memo;

    std::vector<std::string> results;
    std::vector<bot_tool_result_kind> result_kinds;
    std::vector<std::string> result_params;
    std::vector<std::string> result_targets;

    std::vector<bot_item_call> item_calls;
};

/// The pre-authored lines one character owns: `expressions` are its sprites and
/// `presets` its recorded utterances, bundled because a resolver handed the
/// other list would silently accept the wrong kind of reply.
struct bot_repertoire {
    std::vector<std::string> expressions;
    std::vector<std::string> presets;
};

/// Turns the tool calls of one reply into room actions. Scene names resolve
/// against the map the way a peer's move does: folded, so the model's casing
/// never matters, and always checked against the scene the bot stood in when
/// it replied, which keeps the room's own validation in agreement. Unparsable
/// arguments and unknown tools yield a failure result instead of throwing, so
/// one broken call cannot waste the whole reply. `repertoire.presets` lists
/// the preset
/// names a call may name, in the order the server's character holds them, so an
/// accepted index addresses that very list.
/// @throws std::bad_alloc when recording the tool results allocates.
bot_action
bot_apply_tool_calls(const std::vector<engine::online::chat_tool_call> &calls,
                     const data::map &map, std::int32_t scene,
                     const bot_repertoire &repertoire);

/// How many bytes of UTF-8 one bot memo may hold. The note is quoted into the
/// situational prompt of every later round, so a model that wrote itself an
/// essay would pay for it on each call; this leaves room for a page of facts
/// and far more than a note ever needs.
inline constexpr std::size_t bot_memo_bytes = 4000;

/// One assistant body once its leaked reasoning was removed. A provider that
/// thinks inline sometimes publishes its thoughts as the answer, and a thought
/// dump is the longest text a reply ever carries, so it is also what overruns a
/// wire field and hands every client a split code point. `text` is what the
/// room may speak and `stripped` says whether anything at all was removed,
/// which the room logs once instead of silently rewriting what the model said.
struct bot_content_cleaning {
    std::string text;
    bool stripped = false;
};

/// `content` with its inline thinking markers taken out: every paired block
/// goes, a marker whose pair never closes swallows the rest of the body, and a
/// body that lost its opener goes up to its last closer, because everything
/// before that closer was the reasoning. Matching ignores ASCII case and
/// tolerates a longer tag name and an identifier on the closer, which is how a
/// leaked block really arrives. What survives is trimmed of surrounding
/// whitespace, so a reply that was nothing but reasoning comes back empty.
/// @throws std::bad_alloc when cleaning the reply allocates.
bot_content_cleaning bot_sanitize_content(std::string_view content);

/// Whether `text` is well-formed UTF-8 throughout. A fixed-length wire field
/// truncates bytes rather than code points, so one oversized invalid body
/// reaches every client as garbage it cannot render; the room refuses such a
/// line instead of broadcasting it.
bool bot_text_valid_utf8(std::string_view text);

/// The longest leading run of `text` that is whole code points, well-formed
/// UTF-8 and no longer than `limit` bytes. A refused line still deserves a
/// preview, and this is the only cut that is safe to render.
std::string_view bot_utf8_prefix(std::string_view text, std::size_t limit);

/// The line a bot may actually broadcast: `text` clipped to the room's chat
/// field at a code-point boundary, so a long utterance loses its tail instead
/// of arriving split. Empty when nothing valid survives.
std::string_view bot_spoken_text(std::string_view text);

/// The shortest scene path from `from` to `to`, `from` excluded and `to`
/// included; empty when the two are the same scene or no route connects
/// them.
/// @throws std::out_of_range on a malformed scene index; std::bad_alloc when
/// the search allocates.
std::vector<std::int32_t> bot_path_to_scene(const data::map &map,
                                            std::int32_t from, std::int32_t to);

/// The thinking budget a model accepts; `qwen4-max` rejects an explicit
/// budget, so it alone asks for the provider default.
std::uint32_t bot_thinking_budget(std::string_view model);

/// Whether one bot media path still needs resolving: only an empty path with
/// a non-empty rel; a resolved path stays kept, so a catalog that later forgets
/// the file cannot take usable media away, and an empty rel means the character
/// never had that file to resolve.
bool bot_media_needs_resolve(std::string_view path, std::string_view rel);

/// Whether a reported prompt occupancy has outgrown the room's context limit,
/// so the next call must summarize instead of resending a prompt already
/// growing toward the provider's context window.
bool bot_context_needs_compression(std::uint32_t prompt_tokens);

/// Serializes a transcript into the plain lines the summarizer reads, in
/// provider order; heard lines already carry their speaker prefix.
/// @throws std::bad_alloc when building the transcript allocates.
std::string bot_transcript_text(
    const std::vector<engine::online::chat_message> &transcript);

/// The two messages of the summarization call: one system instruction and the
/// whole transcript as one user message.
std::vector<engine::online::chat_message> bot_compression_messages(
    const std::vector<engine::online::chat_message> &transcript);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_BOT_BRAIN_H
