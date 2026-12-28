/* LED access through raw HDA verbs on the codec's hwdep node.
 *
 * On the Envy x360 14-fa0xxx (ALC245, 103c:8c69) the speaker mute LED is
 * bits 2-3 of Realtek COEF register 0x0b, and the mic mute LED is GPIO 2,
 * active low. */

#include "codec.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define VENDOR_ID    0x10ec0245UL
#define SUBSYSTEM_ID 0x103c8c69UL

#define NID_AFG  0x01 /* audio function group: GPIO */
#define NID_COEF 0x20 /* Realtek vendor widget: COEF registers */

#define VERB_SET_COEF_INDEX 0x500
#define VERB_SET_COEF       0x400
#define VERB_GET_COEF       0xc00
#define VERB_GET_GPIO_DATA  0xf15
#define VERB_GET_GPIO_MASK  0xf16
#define VERB_GET_GPIO_DIR   0xf17
#define VERB_SET_GPIO_DATA  0x715
#define VERB_SET_GPIO_MASK  0x716
#define VERB_SET_GPIO_DIR   0x717

#define SPK_COEF 0x0b
#define SPK_MASK 0x0c
#define SPK_ON   0x08
#define SPK_OFF  0x04
#define MIC_GPIO 0x04

/* From the kernel's sound/hda_hwdep.h, which is not exported to userspace. */
struct hda_verb_ioctl {
	uint32_t verb;
	uint32_t res;
};
#define HDA_IOCTL_VERB_WRITE _IOWR('H', 0x11, struct hda_verb_ioctl)

static char codec[32]; /* e.g. "C1D0"; empty until found */
static unsigned long long marked;

static int read_attr(const char *path, char *buf, size_t len)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return -1;
	ssize_t n = read(fd, buf, len - 1);
	close(fd);
	if (n < 0)
		return -1;
	buf[n] = '\0';
	return 0;
}

static bool has_id(const char *name, const char *attr, unsigned long want)
{
	char path[128], buf[32];
	snprintf(path, sizeof path, "/sys/class/sound/hw%s/%s", name, attr);
	return read_attr(path, buf, sizeof buf) == 0 && strtoul(buf, NULL, 0) == want;
}

/* Card numbers can change between boots, so look the codec up by ID. */
static int find_codec(void)
{
	if (codec[0])
		return 0;
	DIR *dir = opendir("/sys/class/sound");
	if (dir) {
		struct dirent *e;
		while (!codec[0] && (e = readdir(dir))) {
			const char *name = e->d_name + 2;
			if (strncmp(e->d_name, "hwC", 3) != 0 || strlen(name) >= sizeof codec)
				continue;
			if (has_id(name, "vendor_id", VENDOR_ID) &&
			    has_id(name, "subsystem_id", SUBSYSTEM_ID))
				strcpy(codec, name);
		}
		closedir(dir);
	}
	if (codec[0])
		return 0;
	errno = ENODEV;
	return -1;
}

/* The node is exclusive, so callers must not keep it open. */
static int open_codec(void)
{
	char path[64];
	if (find_codec() < 0)
		return -1;
	snprintf(path, sizeof path, "/dev/snd/hw%s", codec);
	int fd = open(path, O_RDWR | O_CLOEXEC);
	if (fd < 0)
		codec[0] = '\0'; /* look it up again next time */
	return fd;
}

static int close_codec(int fd, int ret)
{
	int saved = errno;
	close(fd);
	errno = saved;
	return ret;
}

/* Returns the codec's response, or -1 on error. */
static int64_t verb(int fd, uint32_t nid, uint32_t cmd, uint32_t param)
{
	struct hda_verb_ioctl v = { .verb = nid << 24 | cmd << 8 | param };
	if (ioctl(fd, HDA_IOCTL_VERB_WRITE, &v) < 0)
		return -1;
	return v.res;
}

static int64_t get_coef(int fd)
{
	if (verb(fd, NID_COEF, VERB_SET_COEF_INDEX, SPK_COEF) < 0)
		return -1;
	int64_t v = verb(fd, NID_COEF, VERB_GET_COEF, 0);
	return v < 0 ? -1 : v & 0xffff;
}

static int set_speaker(int fd, bool on)
{
	int64_t old = get_coef(fd);
	if (old < 0)
		return -1;
	uint32_t new = ((uint32_t)old & ~(uint32_t)SPK_MASK) | (on ? SPK_ON : SPK_OFF);
	if (new == old)
		return 0;
	if (verb(fd, NID_COEF, VERB_SET_COEF_INDEX, SPK_COEF) < 0 ||
	    verb(fd, NID_COEF, VERB_SET_COEF, new) < 0)
		return -1;
	return 0;
}

static int set_mic(int fd, bool on)
{
	int64_t mask = verb(fd, NID_AFG, VERB_GET_GPIO_MASK, 0);
	int64_t dir = verb(fd, NID_AFG, VERB_GET_GPIO_DIR, 0);
	int64_t data = verb(fd, NID_AFG, VERB_GET_GPIO_DATA, 0);
	if (mask < 0 || dir < 0 || data < 0)
		return -1;
	data = on ? data & ~MIC_GPIO : data | MIC_GPIO;
	if (verb(fd, NID_AFG, VERB_SET_GPIO_MASK, (mask | MIC_GPIO) & 0xff) < 0 ||
	    verb(fd, NID_AFG, VERB_SET_GPIO_DIR, (dir | MIC_GPIO) & 0xff) < 0 ||
	    verb(fd, NID_AFG, VERB_SET_GPIO_DATA, data & 0xff) < 0)
		return -1;
	return 0;
}

int codec_set(unsigned which, unsigned on)
{
	int fd = open_codec();
	if (fd < 0)
		return -1;
	int ret = 0;
	if (which & LED_SPEAKER)
		ret = set_speaker(fd, on & LED_SPEAKER);
	if (ret == 0 && which & LED_MIC)
		ret = set_mic(fd, on & LED_MIC);
	return close_codec(fd, ret);
}

int codec_get(enum led_state *speaker, enum led_state *mic)
{
	int fd = open_codec();
	if (fd < 0)
		return -1;
	int64_t coef = get_coef(fd);
	int64_t mask = verb(fd, NID_AFG, VERB_GET_GPIO_MASK, 0);
	int64_t dir = verb(fd, NID_AFG, VERB_GET_GPIO_DIR, 0);
	int64_t data = verb(fd, NID_AFG, VERB_GET_GPIO_DATA, 0);
	if (coef < 0 || mask < 0 || dir < 0 || data < 0)
		return close_codec(fd, -1);

	coef &= SPK_MASK;
	*speaker = coef == SPK_ON ? LED_ON : coef == SPK_OFF ? LED_OFF : LED_UNKNOWN;
	*mic = !(mask & dir & MIC_GPIO) ? LED_UNKNOWN : data & MIC_GPIO ? LED_OFF : LED_ON;
	return close_codec(fd, 0);
}

static int power_attr(const char *attr, char *buf, size_t len)
{
	char path[128];
	if (find_codec() < 0)
		return -1;
	snprintf(path, sizeof path, "/sys/bus/hdaudio/devices/hdaudio%s/power/%s", codec, attr);
	return read_attr(path, buf, len);
}

static unsigned long long suspended_ms(void)
{
	char buf[32];
	return power_attr("runtime_suspended_time", buf, sizeof buf) < 0
		? 0 : strtoull(buf, NULL, 10);
}

void codec_mark(void)
{
	marked = suspended_ms();
}

bool codec_woke(void)
{
	char buf[32];
	return power_attr("runtime_status", buf, sizeof buf) == 0 &&
	       strncmp(buf, "active", 6) == 0 && suspended_ms() != marked;
}
