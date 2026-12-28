/* Two processes: this one stays root and only writes LEDs. A child gives up
 * root, talks to the user's PipeWire, and sends one byte per change. */

#include "daemon.h"
#include "codec.h"
#include "watch.h"

#include <dirent.h>
#include <err.h>
#include <errno.h>
#include <grp.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>

#define POLL_MS  2000 /* how often to check whether the chip slept */
#define RETRY_MS 3000 /* wait for a login, or for PipeWire to come back */

static int report_fd;

static void report(unsigned muted)
{
	unsigned char byte = (unsigned char)muted;
	if (write(report_fd, &byte, 1) != 1)
		_exit(1);
}

static bool socket_path(char *buf, size_t len, uid_t uid)
{
	struct stat st;
	snprintf(buf, len, "/run/user/%u/pulse/native", (unsigned)uid);
	return stat(buf, &st) == 0 && S_ISSOCK(st.st_mode) && st.st_uid == uid;
}

/* Find a non-root user with a running sound server. */
static struct passwd *find_user(const char *user)
{
	char path[64];
	if (user) {
		struct passwd *pw = getpwnam(user);
		return pw && socket_path(path, sizeof path, pw->pw_uid) ? pw : NULL;
	}
	struct passwd *found = NULL;
	DIR *dir = opendir("/run/user");
	if (!dir)
		return NULL;
	struct dirent *e;
	while (!found && (e = readdir(dir))) {
		char *end;
		unsigned long uid = strtoul(e->d_name, &end, 10);
		if (*end || uid == 0 || !socket_path(path, sizeof path, (uid_t)uid))
			continue;
		found = getpwuid((uid_t)uid);
	}
	closedir(dir);
	return found;
}

static _Noreturn void child(const struct passwd *pw, int fd)
{
	char runtime[64], server[96];
	sigset_t none;

	if (initgroups(pw->pw_name, pw->pw_gid) < 0 ||
	    setresgid(pw->pw_gid, pw->pw_gid, pw->pw_gid) < 0 ||
	    setresuid(pw->pw_uid, pw->pw_uid, pw->pw_uid) < 0)
		err(1, "cannot switch to %s", pw->pw_name);
	/* After setresuid(), which clears it. */
	prctl(PR_SET_PDEATHSIG, SIGKILL);
	prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);

	snprintf(runtime, sizeof runtime, "/run/user/%u", (unsigned)pw->pw_uid);
	snprintf(server, sizeof server, "unix:%s/pulse/native", runtime);
	clearenv();
	setenv("HOME", pw->pw_dir, 1);
	setenv("XDG_RUNTIME_DIR", runtime, 1);
	sigemptyset(&none);
	sigprocmask(SIG_SETMASK, &none, NULL);

	report_fd = fd;
	watch_mutes(server, report);
	_exit(0);
}

/* Returns the read end of the child's pipe, or -1. */
static int start_child(const char *user, pid_t *pid)
{
	int fds[2];
	struct passwd *pw = find_user(user);
	if (!pw)
		return -1;
	if (pipe2(fds, O_CLOEXEC) < 0) {
		warn("pipe");
		return -1;
	}
	*pid = fork();
	if (*pid == 0) {
		close(fds[0]);
		child(pw, fds[1]);
	}
	close(fds[1]);
	if (*pid < 0) {
		warn("fork");
		close(fds[0]);
		return -1;
	}
	return fds[0];
}

/* Seconds the machine has spent asleep since boot. */
static double slept(void)
{
	struct timespec b, m;
	clock_gettime(CLOCK_BOOTTIME, &b);
	clock_gettime(CLOCK_MONOTONIC, &m);
	return (double)(b.tv_sec - m.tv_sec) + (double)(b.tv_nsec - m.tv_nsec) / 1e9;
}

int daemon_run(const char *user)
{
	enum led_state spk, mic;
	if (codec_get(&spk, &mic) < 0)
		err(1, errno == ENODEV ? "unsupported hardware" : "cannot access the audio codec");
	if (user) {
		struct passwd *pw = getpwnam(user);
		if (!pw || pw->pw_uid == 0)
			errx(1, "%s: %s", user, pw ? "refusing to use root" : "no such user");
	}

	sigset_t stop;
	sigemptyset(&stop);
	sigaddset(&stop, SIGTERM);
	sigaddset(&stop, SIGINT);
	sigprocmask(SIG_BLOCK, &stop, NULL);
	int sig = signalfd(-1, &stop, SFD_CLOEXEC);
	if (sig < 0)
		err(1, "signalfd");

	pid_t pid = -1;
	int fd = -1;
	unsigned muted = 0;
	bool dirty = true;
	double asleep = slept();

	for (;;) {
		if (fd < 0)
			fd = start_child(user, &pid);

		if (dirty || codec_woke() || slept() - asleep > 1) {
			dirty = codec_set(LED_BOTH, muted) < 0;
			if (dirty)
				warn("cannot set LEDs, will retry");
			codec_mark();
			asleep = slept();
		}

		struct pollfd p[] = { { .fd = sig, .events = POLLIN }, { .fd = fd, .events = POLLIN } };
		if (poll(p, 2, fd < 0 ? RETRY_MS : POLL_MS) <= 0)
			continue;
		if (p[0].revents)
			break;

		unsigned char buf[64];
		ssize_t n = read(fd, buf, sizeof buf);
		if (n > 0) {
			muted = buf[n - 1] & LED_BOTH; /* only the newest matters */
		} else { /* logged out, or PipeWire stopped */
			close(fd);
			fd = -1;
			waitpid(pid, NULL, 0);
			muted = 0;
			/* Don't spin if the server accepts and drops us. */
			if (poll(p, 1, RETRY_MS) > 0)
				break;
		}
		dirty = true;
	}

	if (fd >= 0) {
		kill(pid, SIGKILL);
		waitpid(pid, NULL, 0);
	}
	if (codec_set(LED_BOTH, 0) < 0)
		warn("cannot turn LEDs off");
	return 0;
}
