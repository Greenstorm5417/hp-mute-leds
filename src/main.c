#include "codec.h"
#include "daemon.h"
#include "watch.h"

#include <err.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char usage[] =
	"usage: hp-mute-leds COMMAND\n"
	"\n"
	"  status                 show whether each LED is lit\n"
	"  on  [speaker|mic]      light one LED, or both\n"
	"  off [speaker|mic]      turn off one LED, or both\n"
	"  watch                  print mute changes without touching the LEDs\n"
	"  daemon [-u USER]       make the LEDs follow the mute state; without -u,\n"
	"                         follows whoever is logged in\n"
	"  help, version\n"
	"\n"
	"Everything except watch, help and version needs root.\n"
	"A running daemon overrides on and off at the next mute change.\n";

static int bad_usage(void)
{
	fputs(usage, stderr);
	return 2;
}

static void need_root(void)
{
	if (geteuid() != 0)
		errx(1, "must be run as root");
}

static void codec_fail(void)
{
	if (errno == ENODEV)
		errx(1, "unsupported hardware: no ALC245 codec with ID 103c:8c69");
	err(1, "cannot access the audio codec");
}

static const char *led_name(enum led_state s)
{
	return s == LED_ON ? "on" : s == LED_OFF ? "off" : "unknown";
}

static void print_mutes(unsigned muted)
{
	printf("speaker: %s, mic: %s\n", muted & LED_SPEAKER ? "muted" : "unmuted",
	       muted & LED_MIC ? "muted" : "unmuted");
	fflush(stdout);
}

int main(int argc, char **argv)
{
	const char *cmd = argc > 1 ? argv[1] : "";

	if (!strcmp(cmd, "on") || !strcmp(cmd, "off")) {
		unsigned which = LED_BOTH;
		if (argc == 3 && !strcmp(argv[2], "speaker"))
			which = LED_SPEAKER;
		else if (argc == 3 && !strcmp(argv[2], "mic"))
			which = LED_MIC;
		else if (argc != 2)
			return bad_usage();
		need_root();
		if (codec_set(which, cmd[1] == 'n' ? which : 0) < 0)
			codec_fail();
		return 0;
	}
	if (!strcmp(cmd, "daemon")) {
		if (argc != 2 && !(argc == 4 && !strcmp(argv[2], "-u")))
			return bad_usage();
		need_root();
		return daemon_run(argc == 4 ? argv[3] : NULL);
	}
	if (argc != 2)
		return bad_usage();
	if (!strcmp(cmd, "status")) {
		enum led_state speaker, mic;
		need_root();
		if (codec_get(&speaker, &mic) < 0)
			codec_fail();
		printf("speaker: %s\nmic: %s\n", led_name(speaker), led_name(mic));
		return 0;
	}
	if (!strcmp(cmd, "watch")) {
		watch_mutes(NULL, print_mutes);
		errx(1, "lost connection to the sound server");
	}
	if (!strcmp(cmd, "help") || !strcmp(cmd, "--help") || !strcmp(cmd, "-h")) {
		fputs(usage, stdout);
		return 0;
	}
	if (!strcmp(cmd, "version") || !strcmp(cmd, "--version")) {
		puts("hp-mute-leds " VERSION);
		return 0;
	}
	return bad_usage();
}
