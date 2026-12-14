#ifndef MANOTETE_APPS_STARTUP_H
#define MANOTETE_APPS_STARTUP_H

namespace manotete::apps {
/** Applies the platform setup, the selected language and the startup log record
    every launch needs, before SDL creates a window or an event queue. */
void begin_startup();

/** Ends the process the same way however it ran: the shutdown record, the log
    file, then a terminal that is closing. */
int finish_process(int code);
} // namespace manotete::apps

#endif // MANOTETE_APPS_STARTUP_H
