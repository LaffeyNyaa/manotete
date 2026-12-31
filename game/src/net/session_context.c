#include "manotete/game/net/session_context.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/assets/voice.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/session.h"

void mano_session_context_init(mano_session_context_t *context) {
    if (context == NULL) {
        return;
    }

    memset(context, 0, sizeof(*context));
}

void mano_session_context_destroy(mano_session_context_t *context) {
    if (context == NULL) {
        return;
    }

    // The voice runtime owns worker threads that block on its condition, so it
    // must be joined and released before the context fields it borrows go away.
    mano_asset_voice_destroy((mano_asset_voice_t *)context->voice);
    context->voice = NULL;

    mano_net_str_list_destroy(context->script_library,
                              context->script_library_count);

    mano_net_str_list_destroy(context->script_teleport_scenes,
                              context->script_teleport_scenes_count);

    mano_net_str_list_destroy(context->boot_hash_paths,
                              context->boot_hash_count);

    mano_net_str_list_destroy(context->voice_prep_paths,
                              context->voice_prep_count);

    MANO_NET_LIST_DESTROY(&context->cooldowns);

    for (size_t index = 0U; index < context->owned.count; ++index) {
        free(context->owned.items[index].rel);
        free(context->owned.items[index].path);
    }

    MANO_NET_LIST_DESTROY(&context->owned);

    for (size_t index = 0U; index < context->offer_done.count; ++index) {
        free(context->offer_done.items[index].rel);
        free(context->offer_done.items[index].path);
    }

    MANO_NET_LIST_DESTROY(&context->offer_done);

    for (size_t index = 0U; index < context->upload_done.count; ++index) {
        free(context->upload_done.items[index].rel);
        free(context->upload_done.items[index].path);
        free(context->upload_done.items[index].data);
    }

    MANO_NET_LIST_DESTROY(&context->upload_done);
    MANO_NET_LIST_DESTROY(&context->pending_downloads);
    free(context->upload_data);
    context->upload_data = NULL;
    context->upload_data_size = 0U;

    for (size_t index = 0U; index < context->bots.count; ++index) {
        free(context->bots.items[index].character_name);
    }

    MANO_NET_LIST_DESTROY(&context->bots);

    for (size_t index = 0U; index < context->bot_log.count; ++index) {
        free(context->bot_log.items[index].speaker);
        free(context->bot_log.items[index].text);
    }

    MANO_NET_LIST_DESTROY(&context->bot_log);

    for (size_t index = 0U; index < context->pending_script_uploads.count;
         ++index) {
        free(context->pending_script_uploads.items[index].name);
        free(context->pending_script_uploads.items[index].rel);
        free(context->pending_script_uploads.items[index].path);
    }

    MANO_NET_LIST_DESTROY(&context->pending_script_uploads);

    for (size_t index = 0U; index < context->retained_voices.count; ++index) {
        free(context->retained_voices.items[index].samples);
    }

    MANO_NET_LIST_DESTROY(&context->retained_voices);

    mano_net_str_clear(&context->script_feedback_key);
    mano_net_str_clear(&context->script_playing_name);
    mano_net_str_clear(&context->boot_error);
    mano_net_str_clear(&context->bot_offer_pending);
    mano_net_str_clear(&context->item_feedback_key);
    mano_net_str_clear(&context->item_image_result_path);
    mano_net_str_clear(&context->item_image_source_path);
    mano_net_str_clear(&context->admin_password);
    mano_net_str_clear(&context->bots_provider);
    mano_net_str_clear(&context->bots_model);
    mano_net_str_clear(&context->bots_key);
    mano_net_str_clear(&context->thumbnail_path);
    mano_net_str_clear(&context->join_host);
    mano_net_str_clear(&context->loading_title);
    mano_net_str_clear(&context->loading_detail);
    mano_net_str_clear(&context->loading_sync_detail);
    mano_net_str_clear(&context->loading_error);
    mano_net_str_clear(&context->error);
    free(context->room_scripts);
    context->room_scripts = NULL;
    context->room_scripts_count = 0U;
    mano_playable_role_destroy(&context->claim);
}
