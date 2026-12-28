#ifndef DAEMON_H
#define DAEMON_H

/* Mirror mute state to the LEDs until SIGTERM or SIGINT. `user` may be NULL
 * to follow whoever is logged in. Returns an exit status. */
int daemon_run(const char *user);

#endif
