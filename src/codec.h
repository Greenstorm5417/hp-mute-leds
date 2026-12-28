#ifndef CODEC_H
#define CODEC_H

#include <stdbool.h>

enum led { LED_SPEAKER = 1, LED_MIC = 2, LED_BOTH = 3 };
enum led_state { LED_UNKNOWN = -1, LED_OFF, LED_ON };

/* Set the LEDs selected by `which`; a bit set in `on` lights that LED.
 * Returns 0, or -1 with errno set (ENODEV if this isn't a supported laptop). */
int codec_set(unsigned which, unsigned on);
int codec_get(enum led_state *speaker, enum led_state *mic);

/* True if the chip is awake and has been suspended since the last
 * codec_mark(), in which case it may have forgotten the LED state. */
bool codec_woke(void);
void codec_mark(void);

#endif
