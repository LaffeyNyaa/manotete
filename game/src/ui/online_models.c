#include "manotete/game/ui/online_models.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/tokenhub_client.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/ui_text.h"

const char *const mano_online_tts_provider_ids[MANO_ONLINE_TTS_PROVIDER_COUNT] =
    {
        MANO_DASHSCOPE_PROVIDER_ID,
        MANO_FISHAUDIO_PROVIDER_ID,
};

const char *const mano_online_mt_provider_ids[MANO_ONLINE_MT_PROVIDER_COUNT] = {
    MANO_DASHSCOPE_PROVIDER_ID,
    MANO_TOKENHUB_PROVIDER_ID,
};

const char *const
    mano_online_bots_provider_ids[MANO_ONLINE_BOTS_PROVIDER_COUNT] = {
        MANO_DASHSCOPE_PROVIDER_ID,
        MANO_TOKENHUB_PROVIDER_ID,
        MANO_DEEPSEEK_PROVIDER_ID,
};

static const char *const bots_dashscope_model_ids[] = {
    "qwen3.8-flash",
    "qwen3.8-max",
    "qwen4-max",
    "deepseek-v4.1-flash",
};

static const char *const bots_tokenhub_model_ids[] = {
    "hy4-flash",
    "deepseek/deepseek-flash",
};

static const char *const bots_deepseek_model_ids[] = {"deepseek-flash"};

#define MANO_BOTS_DASHSCOPE_MODEL_COUNT 4U
#define MANO_BOTS_TOKENHUB_MODEL_COUNT 2U
#define MANO_BOTS_DEEPSEEK_MODEL_COUNT 1U

static const char *const *provider_ids_of(mano_online_stage_t stage,
                                          size_t *out_count) {
    switch (stage) {
    case MANO_ONLINE_STAGE_TTS:
        *out_count = MANO_ONLINE_TTS_PROVIDER_COUNT;
        return mano_online_tts_provider_ids;
    case MANO_ONLINE_STAGE_MT:
        *out_count = MANO_ONLINE_MT_PROVIDER_COUNT;
        return mano_online_mt_provider_ids;
    default:
        *out_count = MANO_ONLINE_BOTS_PROVIDER_COUNT;
        return mano_online_bots_provider_ids;
    }
}

static int clamp_index(int value, size_t count) {
    if (count == 0U) {
        return 0;
    }

    if (value < 0) {
        return 0;
    }

    return (size_t)value >= count ? (int)(count - 1U) : value;
}

int mano_online_provider_index_of(mano_online_stage_t stage,
                                  const char *provider_id, size_t size) {
    size_t count = 0U;
    const char *const *ids = provider_ids_of(stage, &count);

    for (size_t index = 0U; index < count; ++index) {
        if (strlen(ids[index]) == size &&
            memcmp(ids[index], provider_id, size) == 0) {
            return (int)index;
        }
    }

    return 0;
}

const char *mano_online_provider_id_at(mano_online_stage_t stage, int index) {
    size_t count = 0U;
    const char *const *ids = provider_ids_of(stage, &count);
    return ids[clamp_index(index, count)];
}

static void append_ids(mano_text_list_t *list, const char *const *ids,
                       size_t count) {
    for (size_t index = 0U; index < count; ++index) {
        mano_text_list_push(list, ids[index], strlen(ids[index]));
    }
}

mano_text_list_t mano_online_model_ids(mano_online_stage_t stage,
                                       int provider_index) {
    mano_text_list_t list;
    mano_text_list_init(&list);
    const char *provider = mano_online_provider_id_at(stage, provider_index);

    switch (stage) {
    case MANO_ONLINE_STAGE_TTS:
        if (strcmp(provider, MANO_FISHAUDIO_PROVIDER_ID) == 0) {
            append_ids(&list, mano_fishaudio_tts_model_ids,
                       MANO_FISHAUDIO_TTS_MODEL_COUNT);
        } else {
            append_ids(&list, mano_dashscope_tts_model_ids,
                       MANO_DASHSCOPE_TTS_MODEL_COUNT);
        }

        break;

    case MANO_ONLINE_STAGE_MT:
        if (strcmp(provider, MANO_TOKENHUB_PROVIDER_ID) == 0) {
            append_ids(&list, mano_tokenhub_mt_model_ids,
                       MANO_TOKENHUB_MT_MODEL_COUNT);
        } else {
            append_ids(&list, mano_dashscope_mt_model_ids,
                       MANO_DASHSCOPE_MT_MODEL_COUNT);
        }

        break;

    default:
        if (strcmp(provider, MANO_TOKENHUB_PROVIDER_ID) == 0) {
            append_ids(&list, bots_tokenhub_model_ids,
                       MANO_BOTS_TOKENHUB_MODEL_COUNT);
        } else if (strcmp(provider, MANO_DEEPSEEK_PROVIDER_ID) == 0) {
            append_ids(&list, bots_deepseek_model_ids,
                       MANO_BOTS_DEEPSEEK_MODEL_COUNT);
        } else {
            append_ids(&list, bots_dashscope_model_ids,
                       MANO_BOTS_DASHSCOPE_MODEL_COUNT);
        }

        break;
    }

    return list;
}

int mano_online_model_index_of(mano_online_stage_t stage, int provider_index,
                               const char *model_id, size_t size) {
    mano_text_list_t models = mano_online_model_ids(stage, provider_index);

    for (size_t index = 0U; index < models.count; ++index) {
        if (strlen(models.items[index]) == size &&
            memcmp(models.items[index], model_id, size) == 0) {
            mano_text_list_destroy(&models);
            return (int)index;
        }
    }

    mano_text_list_destroy(&models);
    return 0;
}

mano_text_result_t mano_online_model_id_at(mano_online_stage_t stage,
                                           int provider_index,
                                           int model_index) {
    mano_text_list_t models = mano_online_model_ids(stage, provider_index);
    const int index = clamp_index(model_index, models.count);
    const size_t size = strlen(models.items[index]);
    char *copy = mano_ui_text_duplicate(models.items[index], size);

    mano_text_list_destroy(&models);

    return (mano_text_result_t){
        .status = copy != NULL ? MANO_OK : MANO_ERR_ALLOC,
        .text = copy,
    };
}
