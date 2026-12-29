#include "manotete/game/recording/recording_recovery.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/journal.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_text.h"

bool mano_recording_recovery_finalize(const char *directory,
                                      size_t directory_size, const char *name,
                                      size_t name_size,
                                      const mano_manifest_t *partial,
                                      mano_manifest_t *out, char **error) {
    if (directory == NULL || name == NULL || out == NULL) {
        return false;
    }

    mano_text_result_t events_path =
        mano_file_join(directory, directory_size, MANO_RECORDING_EVENTS_NAME,
                       sizeof(MANO_RECORDING_EVENTS_NAME) - 1U);

    if (events_path.status != MANO_OK) {
        return mano_recording_text_fail(error, "recordingErrorCorrupt",
                                        sizeof("recordingErrorCorrupt") - 1U);
    }

    mano_recording_event_list_t events = {0};
    char *journal_error = NULL;

    bool ok = mano_journal_read_events(
        events_path.text, strlen(events_path.text), &events, &journal_error);

    free(events_path.text);

    if (!ok) {
        free(journal_error);

        return mano_recording_text_fail(error, "recordingErrorCorrupt",
                                        sizeof("recordingErrorCorrupt") - 1U);
    }

    free(journal_error);

    mano_manifest_t repaired;
    mano_manifest_init(&repaired);

    if (partial != NULL) {
        if (mano_manifest_clone(&repaired, partial) != MANO_OK) {
            mano_recording_event_list_destroy(&events);

            return mano_recording_text_fail(error, "packageErrorSave",
                                            sizeof("packageErrorSave") - 1U);
        }
    }

    if (repaired.format_version == 0) {
        repaired.format_version = MANO_RECORDING_FORMAT_VERSION;
    }

    if (repaired.protocol_version == 0) {
        repaired.protocol_version = (int)MANO_RECORDING_PROTOCOL_VERSION;
    }

    free(repaired.name);
    repaired.name = NULL;
    mano_text_result_t owned_name = mano_recording_text_copy(name, name_size);

    if (owned_name.status != MANO_OK) {
        mano_manifest_destroy(&repaired);
        mano_recording_event_list_destroy(&events);

        return mano_recording_text_fail(error, "packageErrorSave",
                                        sizeof("packageErrorSave") - 1U);
    }

    repaired.name = owned_name.text;
    repaired.recovered = true;

    repaired.duration_ms =
        events.count == 0U ? 0ULL : events.items[events.count - 1U].time_ms;

    repaired.end_ms = repaired.start_ms + (int64_t)repaired.duration_ms;

    mano_recording_event_list_destroy(&events);

    char *write_error = NULL;

    if (!mano_manifest_write(directory, directory_size, &repaired,
                             &write_error)) {
        free(write_error);
        mano_manifest_destroy(&repaired);

        return mano_recording_text_fail(error, "packageErrorSave",
                                        sizeof("packageErrorSave") - 1U);
    }

    free(write_error);

    mano_text_result_t done_path =
        mano_file_join(directory, directory_size, MANO_RECORDING_DONE_NAME,
                       sizeof(MANO_RECORDING_DONE_NAME) - 1U);

    ok = done_path.status == MANO_OK &&
         mano_file_io_write_text(done_path.text, strlen(done_path.text), "",
                                 0U) == MANO_OK;

    free(done_path.text);

    if (!ok) {
        mano_manifest_destroy(&repaired);

        return mano_recording_text_fail(error, "packageErrorSave",
                                        sizeof("packageErrorSave") - 1U);
    }

    mano_manifest_destroy(out);
    *out = repaired;
    return true;
}
