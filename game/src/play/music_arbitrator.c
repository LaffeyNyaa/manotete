#include "manotete/game/play/music_arbitrator.h"

#include <stdlib.h>

#include "manotete/engine/media/audio.h"

struct mano_play_music_arbitrator {
    const void *current_owner;
};

mano_play_music_arbitrator_t *mano_play_music_arbitrator_create(void) {
    mano_play_music_arbitrator_t *arbitrator = calloc(1U, sizeof(*arbitrator));
    return arbitrator;
}

void mano_play_music_arbitrator_destroy(
    mano_play_music_arbitrator_t *arbitrator) {
    free(arbitrator);
}

bool mano_play_music_arbitrator_owned_by(
    const mano_play_music_arbitrator_t *arbitrator, const void *candidate) {
    return arbitrator != NULL && arbitrator->current_owner == candidate;
}

bool mano_play_music_arbitrator_free_or_owned_by(
    const mano_play_music_arbitrator_t *arbitrator, const void *candidate) {
    return arbitrator == NULL || arbitrator->current_owner == NULL ||
           arbitrator->current_owner == candidate;
}

void mano_play_music_arbitrator_claim(mano_play_music_arbitrator_t *arbitrator,
                                      const void *candidate) {
    if (arbitrator != NULL) {
        arbitrator->current_owner = candidate;
    }
}

void mano_play_music_arbitrator_release(
    mano_play_music_arbitrator_t *arbitrator, const void *candidate) {
    if (arbitrator != NULL && arbitrator->current_owner == candidate) {
        arbitrator->current_owner = NULL;
    }
}

void mano_play_music_arbitrator_release_music(
    mano_play_music_arbitrator_t *arbitrator, const mano_audio_t *audio,
    const void *candidate) {
    if (!mano_play_music_arbitrator_owned_by(arbitrator, candidate)) {
        return;
    }

    mano_audio_stop_music(audio, MANO_MUSIC_FADE_SECONDS);
    mano_play_music_arbitrator_release(arbitrator, candidate);
}
