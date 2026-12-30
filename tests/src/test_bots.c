#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/online/chat.h"
#include "manotete/game/data/map.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_item_outcome.h"
#include "manotete/game/net/bot_reply_transcript.h"
#include "manotete/game/net/bot_voice_wait_queue.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_speech.h"
#include "manotete/game/net/server_bots_sync.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/tests/test_harness.h"

static void add_scene(mano_map_t *map, const char *name, float x, float y) {
    (void)mano_map_scene_add(
        map, name, strlen(name),
        (mano_scene_placement_t){.position = {x, y, 0.0F}, .yaw = 0.0F});
}

static mano_map_t test_map(void) {
    mano_map_t map;
    (void)mano_map_init(&map);
    add_scene(&map, "a", 0.0F, 0.0F);
    add_scene(&map, "b", 3.0F, 0.0F);
    add_scene(&map, "c", 0.0F, 3.5F);
    add_scene(&map, "d", 3.0F, 3.5F);
    mano_map_scene_add_adjacent(&map, 0U, 1U);
    mano_map_scene_add_adjacent(&map, 1U, 2U);
    return map;
}

static mano_chat_tool_call_list_t one_call(const char *name,
                                           const char *arguments) {
    mano_chat_tool_call_list_t list = {0};
    list.items = calloc(1U, sizeof(*list.items));
    list.count = 1U;
    list.capacity = 1U;

    (void)mano_chat_tool_call_init(&list.items[0], "id", 2U, name, strlen(name),
                                   arguments, strlen(arguments));

    return list;
}

static mano_bot_action_t
apply(const char *name, const char *arguments, const mano_map_t *map,
      const char *const *expressions, size_t expression_count,
      const char *const *presets, size_t preset_count) {
    mano_chat_tool_call_list_t calls = one_call(name, arguments);

    const mano_bot_repertoire_t repertoire = {
        .expressions = {.items = (char **)expressions,
                        .count = expression_count},
        .presets = {.items = (char **)presets, .count = preset_count},
    };

    mano_bot_action_t action =
        mano_bot_apply_tool_calls(&calls, map, 0, &repertoire);

    mano_chat_tool_call_list_destroy(&calls);
    return action;
}

static void check_prompts_and_tools(void) {
    char *plain = mano_bot_system_prompt("Miko", 4U, "A keeper.", 9U,
                                         MANO_GENDER_FEMALE, NULL, 0U);

    MANO_REQUIRE(plain != NULL);

    MANO_CHECK(strncmp(plain,
                       "You are a character in the game world, and you "
                       "play Miko. You are female.",
                       strlen("You are a character in the game world, and you "
                              "play Miko. You are female.")) == 0);

    char *with_background = mano_bot_system_prompt(
        "Miko", 4U, "A keeper.", 9U, MANO_GENDER_FEMALE, "A shrine.", 9U);

    MANO_REQUIRE(with_background != NULL);

    const char *suffix = "\n\nThe world background is as follows:\n\n---\nA "
                         "shrine.\n---";

    const size_t expected_size = strlen(plain) + strlen(suffix);
    MANO_CHECK_EQ_UINT(expected_size, strlen(with_background));
    MANO_CHECK(strcmp(with_background + strlen(plain), suffix) == 0);
    free(plain);
    free(with_background);

    const char *expressions[] = {"Happy", "Angry"};
    const char *presets[] = {"Greeting"};
    size_t count = 0U;

    mano_chat_tool_t *tools =
        mano_bot_tools(true, expressions, 2U, true, presets, 1U, &count);

    MANO_REQUIRE(tools != NULL);
    MANO_CHECK_EQ_UINT(11U, count);
    mano_bot_tools_destroy(tools, count);

    tools = mano_bot_tools(true, expressions, 2U, true, NULL, 0U, &count);
    MANO_REQUIRE(tools != NULL);
    MANO_CHECK_EQ_UINT(10U, count);
    mano_bot_tools_destroy(tools, count);

    tools = mano_bot_tools(false, NULL, 0U, false, NULL, 0U, &count);
    MANO_REQUIRE(tools != NULL);
    MANO_CHECK_EQ_UINT(7U, count);
    mano_bot_tools_destroy(tools, count);
}

static void check_situational_prompt(void) {
    mano_bot_situation_t situation;
    memset(&situation, 0, sizeof(situation));
    situation.scene_name = "Hall";
    char *prompt = mano_bot_situational_prompt(&situation);
    MANO_REQUIRE(prompt != NULL);
    MANO_CHECK_EQ_STR("Current scene: Hall. You are alone.", prompt);
    free(prompt);

    char *alice = mano_net_str_dup("Alice", 5U);
    char *bob = mano_net_str_dup("Bob", 3U);
    char *present[] = {alice, bob};

    situation.present_names =
        (mano_bot_string_list_t){.items = present, .count = 2U, .capacity = 2U};

    prompt = mano_bot_situational_prompt(&situation);
    MANO_REQUIRE(prompt != NULL);
    MANO_CHECK_EQ_STR("Current scene: Hall. Present here: Alice, Bob.", prompt);
    free(prompt);

    situation.present_names.count = 0U;
    situation.nearby_listeners = true;
    prompt = mano_bot_situational_prompt(&situation);
    MANO_REQUIRE(prompt != NULL);

    MANO_CHECK_EQ_STR("Current scene: Hall. Nobody is in this scene, but "
                      "people nearby can hear you.",
                      prompt);

    free(prompt);

    char *garden = mano_net_str_dup("Garden", 6U);
    char *attic = mano_net_str_dup("Attic", 5U);
    char *adjacent[] = {garden, attic};
    situation.nearby_listeners = false;

    situation.adjacent_names = (mano_bot_string_list_t){
        .items = adjacent, .count = 2U, .capacity = 2U};

    situation.expression = "Happy";
    situation.tone = "gentle";
    situation.memo = "Remember the key";
    prompt = mano_bot_situational_prompt(&situation);
    MANO_REQUIRE(prompt != NULL);

    MANO_CHECK_EQ_STR(
        "Current scene: Hall. You are alone.\nAdjacent scenes: Garden, "
        "Attic.\nYour current expression: Happy.\nYour current delivery tone: "
        "gentle.\nYour memo: Remember the key. This note is yours alone: "
        "nobody else can see it, and it stays until you change it.",
        prompt);

    free(prompt);
    free(alice);
    free(bob);
    free(garden);
    free(attic);
}

static void check_tool_calls(void) {
    mano_map_t map = test_map();
    const char *expressions[] = {"Happy", "Angry"};
    const char *presets[] = {"Alpha", "Beta"};

    mano_bot_action_t action =
        apply("move_to_adjacent_scene", "{\"scene\":\"  B  \"}", &map,
              expressions, 2U, presets, 2U);

    MANO_CHECK(action.move);
    MANO_CHECK_EQ_INT(1, action.scene);
    MANO_REQUIRE(action.result_kinds.count == 1U);
    MANO_CHECK_EQ_INT(MANO_BOT_TOOL_RESULT_MOVED, action.result_kinds.items[0]);
    mano_bot_action_destroy(&action);

    action = apply("move_to_adjacent_scene", "not-json", &map, expressions, 2U,
                   presets, 2U);

    MANO_REQUIRE(action.result_kinds.count == 1U);

    MANO_CHECK_EQ_INT(MANO_BOT_TOOL_RESULT_UNKNOWN_SCENE,
                      action.result_kinds.items[0]);

    mano_bot_action_destroy(&action);

    action = apply("switch_expression", "{\"expression\":\"Sad\"}", &map,
                   expressions, 2U, presets, 2U);

    MANO_REQUIRE(action.result_kinds.count == 1U);

    MANO_CHECK_EQ_INT(MANO_BOT_TOOL_RESULT_UNKNOWN_EXPRESSION,
                      action.result_kinds.items[0]);

    mano_bot_action_destroy(&action);

    action = apply("do_nothing", "{}", &map, NULL, 0U, NULL, 0U);
    MANO_CHECK(action.noop);
    mano_bot_action_destroy(&action);

    action = apply("set_delivery_tone", "{\"tone\":\"happy\"}", &map, NULL, 0U,
                   NULL, 0U);

    MANO_CHECK(action.tone_set);
    MANO_CHECK_EQ_INT(MANO_TTS_TONE_HAPPY, action.tone);
    mano_bot_action_destroy(&action);

    action = apply("set_delivery_tone", "{}", &map, NULL, 0U, NULL, 0U);
    MANO_CHECK(action.tone_set);
    MANO_CHECK_EQ_INT(MANO_TTS_TONE_DEFAULT, action.tone);
    mano_bot_action_destroy(&action);

    MANO_CHECK_EQ_INT(MANO_TTS_TONE_SAD, mano_bot_tone_from_token("sad", 3U));
    MANO_CHECK_EQ_STR("gentle", mano_bot_tone_token(MANO_TTS_TONE_GENTLE));
    MANO_CHECK_EQ_STR("", mano_bot_tone_token(MANO_TTS_TONE_DEFAULT));

    size_t path_count = 0U;
    int32_t *path = mano_bot_path_to_scene(&map, 0, 2, &path_count);
    MANO_REQUIRE(path != NULL);
    MANO_CHECK_EQ_UINT(2U, path_count);
    MANO_CHECK_EQ_INT(1, path[0]);
    MANO_CHECK_EQ_INT(2, path[1]);
    free(path);

    MANO_CHECK_EQ_UINT(0U, mano_bot_thinking_budget("qwen4-max", 9U));
    MANO_CHECK_EQ_UINT(32000U, mano_bot_thinking_budget("deepseek-chat", 13U));
    MANO_CHECK(mano_bot_media_needs_resolve("", 0U, "voices/a.ogg", 12U));

    MANO_CHECK(!mano_bot_media_needs_resolve("C:/cache/a.ogg", 16U,
                                             "voices/a.ogg", 12U));

    MANO_CHECK(!mano_bot_media_needs_resolve("", 0U, "", 0U));
    MANO_CHECK(!mano_bot_context_needs_compression(100000U));
    MANO_CHECK(mano_bot_context_needs_compression(100001U));

    const mano_chat_message_t heard = {"user", 4U, "hi", 2U,
                                       NULL,   0U, NULL, 0U};

    char *transcript = mano_bot_transcript_text(&heard, 1U);
    MANO_REQUIRE(transcript != NULL);
    MANO_CHECK_EQ_STR("hi", transcript);
    free(transcript);

    mano_map_destroy(&map);
}

static void check_memo_and_presets(void) {
    mano_map_t map;
    (void)mano_map_init(&map);
    const char *presets[] = {"Alpha", "Beta"};

    mano_bot_action_t action = apply("set_memo", "{\"memo\":\"keep this\"}",
                                     &map, NULL, 0U, presets, 2U);

    MANO_CHECK(action.memo_set);
    MANO_CHECK_EQ_STR("keep this", action.memo);
    MANO_REQUIRE(action.result_kinds.count == 1U);

    MANO_CHECK_EQ_INT(MANO_BOT_TOOL_RESULT_MEMO_SET,
                      action.result_kinds.items[0]);

    mano_bot_action_destroy(&action);

    char *wide = malloc(4200U + 1U);

    for (size_t index = 0U; index < 1400U; ++index) {
        memcpy(wide + index * 3U, "\xE6\x96\x87", 3U);
    }

    wide[4200U] = '\0';
    char *arguments = malloc(4200U + 32U);
    memcpy(arguments, "{\"memo\":\"", 9U);
    memcpy(arguments + 9U, wide, 4200U);
    memcpy(arguments + 4209U, "\"}", 2U);
    arguments[4211U] = '\0';
    action = apply("set_memo", arguments, &map, NULL, 0U, presets, 2U);
    MANO_CHECK(action.memo_set);
    MANO_CHECK_EQ_UINT(3999U, strlen(action.memo));
    MANO_CHECK(mano_bot_text_valid_utf8(action.memo, strlen(action.memo)));
    MANO_REQUIRE(action.result_kinds.count == 1U);

    MANO_CHECK_EQ_INT(MANO_BOT_TOOL_RESULT_MEMO_TRUNCATED,
                      action.result_kinds.items[0]);

    mano_bot_action_destroy(&action);
    free(wide);
    free(arguments);

    action = apply("set_memo", "{}", &map, NULL, 0U, presets, 2U);
    MANO_CHECK(action.memo_set);
    MANO_CHECK_EQ_STR("", action.memo);
    MANO_REQUIRE(action.result_kinds.count == 1U);

    MANO_CHECK_EQ_INT(MANO_BOT_TOOL_RESULT_MEMO_CLEARED,
                      action.result_kinds.items[0]);

    mano_bot_action_destroy(&action);

    action = apply("speak_preset", "{\"preset\":\"Beta\"}", &map, NULL, 0U,
                   presets, 2U);

    MANO_CHECK(action.preset);
    MANO_CHECK_EQ_UINT(1U, action.preset_index);
    MANO_REQUIRE(action.result_kinds.count == 1U);

    MANO_CHECK_EQ_INT(MANO_BOT_TOOL_RESULT_PRESET_SPOKEN,
                      action.result_kinds.items[0]);

    mano_bot_action_destroy(&action);

    action = apply("speak_preset", "{\"preset\":\"Gamma\"}", &map, NULL, 0U,
                   presets, 2U);

    MANO_CHECK(!action.preset);
    MANO_REQUIRE(action.result_kinds.count == 1U);

    MANO_CHECK_EQ_INT(MANO_BOT_TOOL_RESULT_UNKNOWN_PRESET,
                      action.result_kinds.items[0]);

    mano_bot_action_destroy(&action);

    mano_map_destroy(&map);
}

static void check_items(void) {
    mano_map_t map;
    (void)mano_map_init(&map);

    uint32_t number = 0U;

    MANO_CHECK(
        mano_bot_tool_uint_argument("{\"item\":3}", 10U, "item", 4U, &number));

    MANO_CHECK_EQ_UINT(3U, number);

    MANO_CHECK(
        !mano_bot_tool_uint_argument("{\"item\":0}", 10U, "item", 4U, &number));

    MANO_CHECK(!mano_bot_tool_uint_argument("{\"item\":-1}", 11U, "item", 4U,
                                            &number));

    MANO_CHECK(!mano_bot_tool_uint_argument("{\"item\":\"3\"}", 12U, "item", 4U,
                                            &number));

    MANO_CHECK(!mano_bot_tool_uint_argument("{\"item\":3.0}", 12U, "item", 4U,
                                            &number));

    MANO_CHECK(!mano_bot_tool_uint_argument("{\"item\":3}", 10U, "other", 5U,
                                            &number));

    MANO_CHECK(
        !mano_bot_tool_uint_argument("not-json", 8U, "item", 4U, &number));

    mano_item_definition_t plain;
    memset(&plain, 0, sizeof(plain));
    plain.id = 7U;
    plain.name = "Key";
    char *label = mano_bot_item_label(&plain);
    MANO_REQUIRE(label != NULL);
    MANO_CHECK_EQ_STR("#7 Key", label);
    free(label);

    plain.description = "A rusty\n\tiron key";
    label = mano_bot_item_label(&plain);
    MANO_REQUIRE(label != NULL);
    MANO_CHECK_EQ_STR("#7 Key - A rusty iron key", label);
    free(label);

    mano_bot_action_t action =
        apply("search_item", "{}", &map, NULL, 0U, NULL, 0U);

    MANO_REQUIRE(action.item_calls.count == 1U);
    MANO_CHECK_EQ_INT(MANO_ITEM_ACTION_SEARCH, action.item_calls.items[0].kind);
    MANO_REQUIRE(action.result_kinds.count == 1U);

    MANO_CHECK_EQ_INT(MANO_BOT_TOOL_RESULT_ITEM_SEARCH,
                      action.result_kinds.items[0]);

    mano_bot_action_destroy(&action);

    action = apply("give_item", "{\"item\":8,\"target\":\"  Satou  \"}", &map,
                   NULL, 0U, NULL, 0U);

    MANO_REQUIRE(action.item_calls.count == 1U);
    MANO_CHECK_EQ_INT(MANO_ITEM_ACTION_GIVE, action.item_calls.items[0].kind);
    MANO_CHECK_EQ_UINT(8U, action.item_calls.items[0].item);
    MANO_CHECK_EQ_STR("Satou", action.item_calls.items[0].target);
    mano_bot_action_destroy(&action);

    action =
        apply("show_item", "{\"item\":\"seven\"}", &map, NULL, 0U, NULL, 0U);

    MANO_CHECK_EQ_UINT(0U, action.item_calls.count);
    MANO_REQUIRE(action.result_kinds.count == 1U);

    MANO_CHECK_EQ_INT(MANO_BOT_TOOL_RESULT_ITEM_INVALID_ID,
                      action.result_kinds.items[0]);

    mano_bot_action_destroy(&action);

    action = apply("give_item", "{\"item\":8,\"target\":\"   \"}", &map, NULL,
                   0U, NULL, 0U);

    MANO_CHECK_EQ_UINT(0U, action.item_calls.count);
    MANO_REQUIRE(action.result_kinds.count == 1U);

    MANO_CHECK_EQ_INT(MANO_BOT_TOOL_RESULT_ITEM_TARGET_MISSING,
                      action.result_kinds.items[0]);

    mano_bot_action_destroy(&action);

    mano_map_destroy(&map);
}

static void check_sanitize(void) {
    mano_bot_content_cleaning_t pair =
        mano_bot_sanitize_content("answer <think>hidden </think> done", 35U);

    MANO_REQUIRE(pair.text != NULL);
    MANO_CHECK_EQ_STR("answer  done", pair.text);
    MANO_CHECK(pair.stripped);
    mano_bot_content_cleaning_destroy(&pair);

    mano_bot_content_cleaning_t folded =
        mano_bot_sanitize_content("<THINK>x</THINK>  b ", 20U);

    MANO_REQUIRE(folded.text != NULL);
    MANO_CHECK_EQ_STR("b", folded.text);
    MANO_CHECK(folded.stripped);
    mano_bot_content_cleaning_destroy(&folded);

    const char *plain_text = "plain <b>text</b> (aside)";

    mano_bot_content_cleaning_t plain =
        mano_bot_sanitize_content(plain_text, strlen(plain_text));

    MANO_REQUIRE(plain.text != NULL);
    MANO_CHECK_EQ_STR(plain_text, plain.text);
    MANO_CHECK(!plain.stripped);
    mano_bot_content_cleaning_destroy(&plain);

    const char *lost = "? </think:6124c78e>answer</think:6124c78e>final";

    mano_bot_content_cleaning_t incident =
        mano_bot_sanitize_content(lost, strlen(lost));

    MANO_REQUIRE(incident.text != NULL);
    MANO_CHECK_EQ_STR("final", incident.text);
    MANO_CHECK(incident.stripped);
    mano_bot_content_cleaning_destroy(&incident);

    const char *cut_text = "a </thinkb";

    mano_bot_content_cleaning_t cut =
        mano_bot_sanitize_content(cut_text, strlen(cut_text));

    MANO_REQUIRE(cut.text != NULL);
    MANO_CHECK_EQ_STR(cut_text, cut.text);
    MANO_CHECK(!cut.stripped);
    mano_bot_content_cleaning_destroy(&cut);

    MANO_CHECK(mano_bot_text_valid_utf8("", 0U));
    MANO_CHECK(mano_bot_text_valid_utf8("plain ascii", 11U));
    MANO_CHECK(mano_bot_text_valid_utf8("\xEF\xBF\xBD", 3U));
    MANO_CHECK(!mano_bot_text_valid_utf8("a\xE6\x96", 4U));

    MANO_CHECK(!mano_bot_text_valid_utf8("\x80"
                                         "abc",
                                         4U));

    MANO_CHECK(!mano_bot_text_valid_utf8("\xC0\x80", 2U));
    MANO_CHECK(!mano_bot_text_valid_utf8("\xED\xA0\x80", 3U));
    MANO_CHECK_EQ_UINT(2U, mano_bot_utf8_prefix("ab\xE6\x96\x87!", 7U, 4U));

    MANO_CHECK_EQ_UINT(4U, mano_bot_utf8_prefix("\xF0\x9F\x98\x80"
                                                "tail",
                                                8U, 4U));

    MANO_CHECK_EQ_UINT(0U, mano_bot_utf8_prefix("\xF0\x9F\x98\x80", 4U, 3U));

    MANO_CHECK_EQ_UINT(0U, mano_bot_utf8_prefix("\x80"
                                                "abc",
                                                4U, 3U));
}

static void check_room_bots(void) {
    mano_map_t map = test_map();
    MANO_CHECK(mano_bot_scenes_audible(&map, 0, 1));
    MANO_CHECK(!mano_bot_scenes_audible(&map, 0, 2));
    MANO_CHECK(!mano_bot_scenes_audible(&map, 0, 3));

    MANO_CHECK(mano_bot_in_room(MANO_BOT_STATUS_JOINED));
    MANO_CHECK(!mano_bot_in_room(MANO_BOT_STATUS_WAITINGSYNC));

    MANO_CHECK_EQ_INT(MANO_JOIN_ADMISSION_JOINED,
                      mano_admit_member(false, 0U, 1U));

    MANO_CHECK_EQ_INT(MANO_JOIN_ADMISSION_FULL,
                      mano_admit_member(false, 12U, 12U));

    MANO_CHECK_EQ_INT(MANO_JOIN_ADMISSION_ALREADY_MEMBER,
                      mano_admit_member(true, 12U, 12U));

    mano_server_peer_list_t peers = {0};
    mano_server_peer_t peer;
    memset(&peer, 0, sizeof(peer));
    peer.id = 1U;
    peer.hello = true;
    peer.joined = true;
    MANO_NET_LIST_PUSH(&peers, peer);

    mano_server_bot_list_t bots = {0};
    mano_server_bot_t first;
    memset(&first, 0, sizeof(first));
    first.player_id = 100U;
    first.status = MANO_BOT_STATUS_WAITINGSYNC;
    first.resource_peer = 7U;
    MANO_NET_LIST_PUSH(&bots, first);
    mano_server_bot_t second = first;
    second.player_id = 101U;
    second.status = MANO_BOT_STATUS_JOINED;
    MANO_NET_LIST_PUSH(&bots, second);

    MANO_CHECK_EQ_UINT(3U, mano_member_slots(&peers, bots.count));
    mano_uint32_list_t orphans = mano_orphaned_bot_ids(&bots, &peers);
    MANO_REQUIRE(orphans.count == 2U);
    MANO_CHECK_EQ_UINT(100U, orphans.items[0]);
    MANO_CHECK_EQ_UINT(101U, orphans.items[1]);
    free(orphans.items);
    free(peers.items);
    free(bots.items);

    mano_map_destroy(&map);
}

static void check_voice_wait_queue(void) {
    mano_server_bot_t bot;
    memset(&bot, 0, sizeof(bot));
    bot.next_call_ticks = 50000ULL;

    const mano_bot_voice_wait_t wait = {
        .utterance = 9U, .has_scene = true, .scene = 2};

    mano_bot_voice_wait_push(&bot, &wait, 1000ULL);
    MANO_CHECK_EQ_UINT(1U, bot.voice_wait_count);
    MANO_CHECK_EQ_UINT(9U, mano_bot_voice_wait_slot(&bot, 0U)->utterance);

    for (uint32_t index = 0U; index < MANO_BOT_VOICE_WAIT_LIMIT + 1U; ++index) {
        const mano_bot_voice_wait_t extra = {
            .utterance = 20U + index, .has_scene = true, .scene = 1};

        mano_bot_voice_wait_push(&bot, &extra, 1000ULL);
    }

    MANO_CHECK_EQ_UINT(MANO_BOT_VOICE_WAIT_LIMIT, bot.voice_wait_count);
    MANO_CHECK_EQ_UINT(21U, mano_bot_voice_wait_slot(&bot, 0U)->utterance);
    MANO_CHECK_EQ_UINT(24U, mano_bot_voice_wait_slot(&bot, 3U)->utterance);

    mano_bot_voice_schedule_call(&bot, 40000ULL);
    MANO_CHECK_EQ_UINT(40000ULL, bot.next_call_ticks);
    mano_bot_voice_schedule_call(&bot, 60000ULL);
    MANO_CHECK_EQ_UINT(40000ULL, bot.next_call_ticks);
}

static void check_speech_waits(void) {
    mano_server_bot_t bot;
    memset(&bot, 0, sizeof(bot));
    bot.character_name = "Miko";
    char *spoken = mano_bot_speakable_text("Hello", strlen("Hello"), &bot);
    MANO_REQUIRE(spoken != NULL);
    MANO_CHECK_EQ_STR("Hello", spoken);
    free(spoken);
    MANO_CHECK(mano_bot_speakable_text("a\xE6\x96", 4U, &bot) == NULL);

    mano_server_data_t data;
    memset(&data, 0, sizeof(data));
    data.cooldown_until[1] = 700ULL;

    mano_server_voice_stream_t stream;
    memset(&stream, 0, sizeof(stream));
    stream.utterance = 9U;
    stream.terminal_seen = true;
    stream.projected_end_ticks = UINT64_MAX;
    MANO_NET_LIST_PUSH(&data.voice_streams, stream);

    const mano_bot_voice_wait_t wait = {9U, true, 1};
    bot.voice_wait_count = 0U;
    bot.voice_wait_head = 0U;
    mano_bot_voice_wait_push(&bot, &wait, 0ULL);
    mano_bot_resolve_voice_waits(&bot, &data);
    MANO_CHECK_EQ_UINT(1U, bot.voice_wait_count);

    data.voice_streams.items[0].finished_ticks = 900ULL;
    bot.next_call_ticks = 0ULL;
    mano_bot_resolve_voice_waits(&bot, &data);
    MANO_CHECK_EQ_UINT(0U, bot.voice_wait_count);
    MANO_CHECK(bot.next_call_ticks >= 900ULL);

    free(data.voice_streams.items);
}

void mano_tests_bots(void) {
    check_prompts_and_tools();
    check_situational_prompt();
    check_tool_calls();
    check_memo_and_presets();
    check_items();
    check_sanitize();
    check_room_bots();
    check_voice_wait_queue();
    check_speech_waits();
}
