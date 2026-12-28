#ifndef WATCH_H
#define WATCH_H

/* Connect to a PulseAudio-compatible server (PipeWire's, normally) and call
 * `changed` with a mask of muted devices (LED_SPEAKER, LED_MIC), once at the
 * start and then on every change. `server` may be NULL for the default.
 * Returns when the connection fails or ends. */
void watch_mutes(const char *server, void (*changed)(unsigned muted));

#endif
