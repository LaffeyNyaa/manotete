#include "manotete/game/recording/journal.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/recording/recording_io.h"
#include "manotete/game/recording/recording_text.h"

bool mano_journal_append_events(const char *path, size_t path_size,
                                const mano_recording_text_list_t *lines) {
    return mano_recording_io_append_lines(path, path_size, lines);
}

bool mano_journal_read_events(const char *path, size_t path_size,
                              mano_recording_event_list_t *out, char **error) {
    if (out == NULL) {
        return false;
    }

    mano_recording_text_list_t lines = {0};
    bool ok = mano_recording_io_read_lines(path, path_size, &lines);

    if (!ok) {
        mano_recording_event_list_destroy(out);
        mano_recording_text_list_destroy(&lines);

        return mano_recording_io_fail(error, "packageErrorOpen",
                                      sizeof("packageErrorOpen") - 1U);
    }

    size_t final_line = mano_recording_io_last_content_line(&lines);
    mano_recording_event_list_t result = {0};

    for (size_t index = 0; index < lines.count; ++index) {
        if (lines.items[index][0] == '\0') {
            continue;
        }

        const char *line = lines.items[index];
        mano_recording_event_t decoded = {0};

        if (!mano_recording_event_decode(line, strlen(line), &decoded)) {
            if (index == final_line) {
                break;
            }

            mano_recording_event_list_destroy(&result);
            mano_recording_text_list_destroy(&lines);

            return mano_recording_io_fail(error, "packageErrorFormat",
                                          sizeof("packageErrorFormat") - 1U);
        }

        if (mano_recording_event_list_push(&result, &decoded) != MANO_OK) {
            mano_recording_event_destroy(&decoded);
            mano_recording_event_list_destroy(&result);
            mano_recording_text_list_destroy(&lines);

            return mano_recording_io_fail(error, "packageErrorOpen",
                                          sizeof("packageErrorOpen") - 1U);
        }

        mano_recording_event_destroy(&decoded);
    }

    mano_recording_text_list_destroy(&lines);
    mano_recording_event_list_destroy(out);
    *out = result;
    return true;
}
