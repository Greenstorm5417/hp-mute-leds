#include "watch.h"
#include "codec.h"

#include <stdbool.h>
#include <pulse/pulseaudio.h>

struct watch {
	void (*changed)(unsigned);
	unsigned muted; /* being collected by the running query */
	int last;       /* last reported mask, -1 for none */
	int pending;    /* replies still expected */
	bool again;     /* something changed while a query was running */
};

static void query(pa_context *c, struct watch *w);

static void reply_done(pa_context *c, struct watch *w)
{
	if (--w->pending > 0)
		return;
	if (w->again) {
		query(c, w);
	} else if ((int)w->muted != w->last) {
		w->last = (int)w->muted;
		w->changed(w->muted);
	}
}

/* eol is 0 for an entry, positive at the end, negative if there is no device. */
static void on_sink(pa_context *c, const pa_sink_info *i, int eol, void *data)
{
	struct watch *w = data;
	if (eol)
		reply_done(c, w);
	else if (i->mute)
		w->muted |= LED_SPEAKER;
}

static void on_source(pa_context *c, const pa_source_info *i, int eol, void *data)
{
	struct watch *w = data;
	if (eol)
		reply_done(c, w);
	else if (i->mute)
		w->muted |= LED_MIC;
}

static void run(pa_context *c, pa_operation *op)
{
	if (op)
		pa_operation_unref(op);
	else
		pa_context_disconnect(c);
}

static void query(pa_context *c, struct watch *w)
{
	if (w->pending > 0) {
		w->again = true;
		return;
	}
	w->again = false;
	w->muted = 0;
	w->pending = 2;
	run(c, pa_context_get_sink_info_by_name(c, "@DEFAULT_SINK@", on_sink, w));
	run(c, pa_context_get_source_info_by_name(c, "@DEFAULT_SOURCE@", on_source, w));
}

static void on_event(pa_context *c, pa_subscription_event_type_t type, uint32_t idx, void *data)
{
	(void)type;
	(void)idx;
	query(c, data);
}

static void on_state(pa_context *c, void *data)
{
	if (pa_context_get_state(c) != PA_CONTEXT_READY)
		return;
	pa_context_set_subscribe_callback(c, on_event, data);
	run(c, pa_context_subscribe(c, PA_SUBSCRIPTION_MASK_SINK | PA_SUBSCRIPTION_MASK_SOURCE |
	                            PA_SUBSCRIPTION_MASK_SERVER, NULL, NULL));
	query(c, data);
}

void watch_mutes(const char *server, void (*changed)(unsigned))
{
	struct watch w = { .changed = changed, .last = -1 };
	pa_mainloop *loop = pa_mainloop_new();
	pa_context *c = loop ? pa_context_new(pa_mainloop_get_api(loop), "hp-mute-leds") : NULL;
	if (c) {
		pa_context_set_state_callback(c, on_state, &w);
		if (pa_context_connect(c, server, PA_CONTEXT_NOAUTOSPAWN, NULL) == 0)
			while (PA_CONTEXT_IS_GOOD(pa_context_get_state(c)) &&
			       pa_mainloop_iterate(loop, 1, NULL) >= 0)
				;
		pa_context_set_state_callback(c, NULL, NULL);
		pa_context_disconnect(c);
		pa_context_unref(c);
	}
	if (loop)
		pa_mainloop_free(loop);
}
