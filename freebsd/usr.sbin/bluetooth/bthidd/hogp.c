/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The fbsd-ble authors
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * The HOGP Report Host of hogp.h.  "HOGP" is HID over GATT Profile v1.2,
 * "HIDS" HID Service v1.1 (PROVENANCE.md, S5, S5a).
 *
 * Setup runs in phases.  Each phase starts its GATT procedures at once
 * (gatt.c queues them) and counts them; when the last one completes the
 * next phase starts.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <stdlib.h>
#include <string.h>

#include "gatt.h"
#include "hogp.h"

/* UUIDs, Assigned Numbers */
#define	UUID_HID_SERVICE		0x1812
#define	UUID_DEVICE_INFORMATION		0x180a
#define	UUID_BATTERY_SERVICE		0x180f
#define	UUID_REPORT			0x2a4d
#define	UUID_REPORT_MAP			0x2a4b
#define	UUID_HID_INFORMATION		0x2a4a
#define	UUID_PNP_ID			0x2a50
#define	UUID_REPORT_REFERENCE		0x2908
#define	UUID_EXTERNAL_REPORT_REFERENCE	0x2907

#define	MAX_SERVICES	8
#define	MAX_CHARS	64
#define	MAX_EXT_REFS	8

enum svc_kind { SVC_HID, SVC_DIS, SVC_BATTERY };

enum phase {
	PH_IDLE,
	PH_SERVICES,
	PH_CHARACTERISTICS,
	PH_DESCRIPTORS,
	PH_READS,
	PH_NOTIFICATIONS,
	PH_DONE,
};

struct hsvc {
	struct hogp	*h;
	enum svc_kind	 kind;
	uint16_t	 start, end;
	int		 first_char;	/* index of its first in chars[] */
};

struct hchar {
	uint16_t	 decl, vh, end;
	uint8_t		 props;
	uint16_t	 uuid;		/* 0 for 128-bit UUIDs */
	enum svc_kind	 kind;
};

struct hreport {
	struct hogp	*h;
	uint16_t	 vh, end;
	uint16_t	 cccd, ref;
	uint8_t		 props;
	uint8_t		 id, type;
	int		 usable;	/* its Report Reference was read */
};

struct hogp {
	struct gatt_client	*gc;
	const struct hogp_ops	*ops;
	void			*arg;
	int			 read_map;
	enum phase		 phase;
	int			 pending;
	int			 error;

	struct hsvc		 svcs[MAX_SERVICES];
	int			 nsvcs;
	struct hchar		 chars[MAX_CHARS];
	int			 nchars;
	struct hreport		 reports[HOGP_MAX_REPORTS];
	int			 nreports;
	uint16_t		 map_vh, map_end, info_vh, pnp_vh;
	uint16_t		 ext_refs[MAX_EXT_REFS];
	int			 next_refs;
	uint8_t			*map;
	struct hogp_info	 info;
};

static void	next_phase(struct hogp *h);

struct hogp *
hogp_new(struct gatt_client *gc, const struct hogp_ops *ops, void *arg,
    int read_report_map)
{
	struct hogp *h;

	if ((h = calloc(1, sizeof(*h))) == NULL)
		return (NULL);
	h->gc = gc;
	h->ops = ops;
	h->arg = arg;
	h->read_map = read_report_map;
	return (h);
}

void
hogp_free(struct hogp *h)
{

	if (h == NULL)
		return;
	free(h->map);
	free(h);
}

const struct hogp_info *
hogp_info(const struct hogp *h)
{

	return (&h->info);
}

static void
finish(struct hogp *h, int error)
{

	h->phase = PH_DONE;
	h->ops->ready(h->arg, error);
}

/* A procedure of the current phase ended. */
static void
done(struct hogp *h, int error)
{

	if (error != 0 && h->error == 0)
		h->error = error;
	if (--h->pending == 0)
		next_phase(h);
}

static void
on_done(void *arg, int error)
{

	done(arg, error);
}

/*
 * Start a procedure, counted before it starts: gatt.c may complete it
 * before returning (a send error, a characteristic with no descriptors).
 * The phase's own hold on the count (see next_phase) keeps such an early
 * completion from ending the phase.
 */
#define	START(h, call) do {						\
	(h)->pending++;							\
	if ((call) != 0) {						\
		(h)->pending--;						\
		if ((h)->error == 0)					\
			(h)->error = GATT_ERR_CLOSED;			\
	}								\
} while (0)

/* --- Phase 1: services (HOGP 4.5.1-4.5.3) --- */

static void
on_service(void *arg, uint16_t start, uint16_t end,
    const struct gatt_uuid *uuid)
{
	struct hogp *h = arg;
	struct hsvc *s;
	uint16_t u;

	if (!gatt_uuid_get16(uuid, &u))
		return;
	if (u == UUID_HID_SERVICE)
		h->info.nservices++;
	if (u == UUID_BATTERY_SERVICE)
		h->info.have_battery = 1;
	if ((u == UUID_HID_SERVICE && h->info.nservices > 1) ||
	    h->nsvcs == MAX_SERVICES)
		return;			/* only the first HID Service */
	switch (u) {
	case UUID_HID_SERVICE:
	case UUID_DEVICE_INFORMATION:
	case UUID_BATTERY_SERVICE:
		s = &h->svcs[h->nsvcs++];
		s->h = h;
		s->kind = u == UUID_HID_SERVICE ? SVC_HID :
		    u == UUID_DEVICE_INFORMATION ? SVC_DIS : SVC_BATTERY;
		s->start = start;
		s->end = end;
		break;
	}
}

int
hogp_start(struct hogp *h)
{

	if (h->phase != PH_IDLE)
		return (-1);
	h->phase = PH_SERVICES;
	h->pending = 1;			/* held until everything is started */
	START(h, gatt_discover_services(h->gc, on_service, on_done, h));
	done(h, 0);
	return (0);
}

/* --- Phase 2: characteristics (HOGP 4.6.1-4.6.3) --- */

static void
on_char(void *arg, uint16_t decl, uint8_t props, uint16_t vh,
    const struct gatt_uuid *uuid)
{
	struct hsvc *s = arg;
	struct hogp *h = s->h;
	struct hchar *c;
	uint16_t u;

	if (h->nchars == MAX_CHARS)
		return;
	/*
	 * gatt.c runs the discoveries one after another, so a service's
	 * characteristics arrive together.  The previous characteristic of
	 * the same service ends before this declaration.
	 */
	if (s->first_char < 0)
		s->first_char = h->nchars;
	else
		h->chars[h->nchars - 1].end = decl - 1;
	c = &h->chars[h->nchars++];
	c->decl = decl;
	c->vh = vh;
	c->end = s->end;
	c->props = props;
	c->uuid = gatt_uuid_get16(uuid, &u) ? u : 0;
	c->kind = s->kind;
}

static void
on_svc_done(void *arg, int error)
{
	struct hsvc *s = arg;

	done(s->h, error);
}

static void
start_characteristics(struct hogp *h)
{
	struct hsvc *s;
	int i;

	for (i = 0; i < h->nsvcs; i++) {
		s = &h->svcs[i];
		s->first_char = -1;
		START(h, gatt_discover_characteristics(h->gc, s->start,
		    s->end, on_char, on_svc_done, s));
	}
}

/* --- Phase 3: descriptors --- */

static void
on_report_desc(void *arg, uint16_t handle, const struct gatt_uuid *uuid)
{
	struct hreport *r = arg;

	if (gatt_uuid_is16(uuid, GATT_UUID_CCC))
		r->cccd = handle;
	else if (gatt_uuid_is16(uuid, UUID_REPORT_REFERENCE))
		r->ref = handle;
}

static void
on_report_done(void *arg, int error)
{
	struct hreport *r = arg;

	done(r->h, error);
}

static void
on_map_desc(void *arg, uint16_t handle, const struct gatt_uuid *uuid)
{
	struct hogp *h = arg;

	if (gatt_uuid_is16(uuid, UUID_EXTERNAL_REPORT_REFERENCE) &&
	    h->next_refs < MAX_EXT_REFS)
		h->ext_refs[h->next_refs++] = handle;
}

static void
start_descriptors(struct hogp *h)
{
	struct hchar *c;
	struct hreport *r;
	int i;

	for (i = 0; i < h->nchars; i++) {
		c = &h->chars[i];
		if (c->kind == SVC_HID && c->uuid == UUID_REPORT &&
		    h->nreports < HOGP_MAX_REPORTS) {
			r = &h->reports[h->nreports++];
			r->h = h;
			r->vh = c->vh;
			r->end = c->end;
			r->props = c->props;
		} else if (c->kind == SVC_HID && c->uuid == UUID_REPORT_MAP) {
			h->map_vh = c->vh;
			h->map_end = c->end;
		} else if (c->kind == SVC_HID &&
		    c->uuid == UUID_HID_INFORMATION) {
			h->info_vh = c->vh;
		} else if (c->kind == SVC_DIS && c->uuid == UUID_PNP_ID) {
			h->pnp_vh = c->vh;
		}
	}

	/* HOGP 4.6.1.2: each Report's CCC and Report Reference */
	for (i = 0; i < h->nreports; i++) {
		r = &h->reports[i];
		START(h, gatt_discover_descriptors(h->gc, r->vh + 1, r->end,
		    on_report_desc, on_report_done, r));
	}
	/* HOGP 4.6.1.1: the Report Map's External Report References */
	if (h->map_vh != 0)
		START(h, gatt_discover_descriptors(h->gc, h->map_vh + 1,
		    h->map_end, on_map_desc, on_done, h));
}

/* --- Phase 4: reads --- */

static void
on_ref(void *arg, int error, const uint8_t *v, size_t len)
{
	struct hreport *r = arg;

	/* HIDS Table 2.7; a report without one cannot be routed */
	if (error == 0 && len == 2 && v[1] >= HOGP_REPORT_INPUT &&
	    v[1] <= HOGP_REPORT_FEATURE) {
		r->id = v[0];
		r->type = v[1];
		r->usable = 1;
	}
	done(r->h, 0);
}

static void
on_info(void *arg, int error, const uint8_t *v, size_t len)
{
	struct hogp *h = arg;

	/* HIDS Table 2.16 */
	if (error == 0 && len >= 4) {
		h->info.bcd_hid = le16dec(&v[0]);
		h->info.country_code = v[2];
		h->info.flags = v[3];
	}
	done(h, 0);
}

static void
on_pnp(void *arg, int error, const uint8_t *v, size_t len)
{
	struct hogp *h = arg;

	/*
	 * PnP ID (Device Information Service): source, vendor, product,
	 * version.
	 */
	if (error == 0 && len >= 7) {
		h->info.have_pnp = 1;
		h->info.vendor_id_source = v[0];
		h->info.vendor_id = le16dec(&v[1]);
		h->info.product_id = le16dec(&v[3]);
		h->info.version = le16dec(&v[5]);
	}
	done(h, 0);
}

static void
on_ext_ref(void *arg, int error __unused, const uint8_t *v __unused,
    size_t len __unused)
{

	/* Read as HOGP 4.7 asks; reports in other services are not used. */
	done(arg, 0);
}

static void
on_map(void *arg, int error, const uint8_t *v, size_t len)
{
	struct hogp *h = arg;

	if (error == 0 && len > 0 && (h->map = malloc(len)) != NULL) {
		memcpy(h->map, v, len);
		h->info.report_map = h->map;
		h->info.report_map_len = len;
	}
	done(h, error);
}

static void
start_reads(struct hogp *h)
{
	struct hreport *r;
	int i;

	for (i = 0; i < h->nreports; i++) {
		r = &h->reports[i];
		if (r->ref != 0)
			START(h, gatt_read(h->gc, r->ref, on_ref, r));
	}
	if (h->info_vh != 0)
		START(h, gatt_read(h->gc, h->info_vh, on_info, h));
	if (h->pnp_vh != 0)
		START(h, gatt_read(h->gc, h->pnp_vh, on_pnp, h));
	for (i = 0; i < h->next_refs; i++)
		START(h, gatt_read(h->gc, h->ext_refs[i], on_ext_ref, h));
	if (h->read_map && h->map_vh != 0)
		START(h, gatt_read(h->gc, h->map_vh, on_map, h));
}

/* --- Phase 5: notifications (HOGP 4.8) --- */

static void
start_notifications(struct hogp *h)
{
	struct hreport *r;
	uint8_t v[2];
	int i;

	le16enc(v, GATT_CCC_NOTIFY);
	for (i = 0; i < h->nreports; i++) {
		r = &h->reports[i];
		if (!r->usable)
			continue;
		if (r->type == HOGP_REPORT_OUTPUT)
			h->info.noutput++;
		if (r->type != HOGP_REPORT_INPUT || r->cccd == 0)
			continue;
		h->info.ninput++;
		START(h, gatt_write(h->gc, r->cccd, v, sizeof(v), on_done, h));
	}
}

static void
next_phase(struct hogp *h)
{

	if (h->error != 0) {
		finish(h, h->error);
		return;
	}
	/* Hold the count at 1 while starting, so nothing ends the phase */
	h->pending = 1;
	switch (h->phase) {
	case PH_SERVICES:
		if (h->info.nservices == 0) {
			finish(h, HOGP_ERR_NO_HID_SERVICE);
			return;
		}
		h->phase = PH_CHARACTERISTICS;
		start_characteristics(h);
		break;
	case PH_CHARACTERISTICS:
		h->phase = PH_DESCRIPTORS;
		start_descriptors(h);
		break;
	case PH_DESCRIPTORS:
		h->phase = PH_READS;
		start_reads(h);
		break;
	case PH_READS:
		h->phase = PH_NOTIFICATIONS;
		start_notifications(h);
		if (h->info.ninput == 0) {
			finish(h, HOGP_ERR_NO_REPORTS);
			return;
		}
		break;
	case PH_NOTIFICATIONS:
		finish(h, 0);
		return;
	default:
		return;
	}
	done(h, 0);
}

/* --- Reports --- */

void
hogp_value(struct hogp *h, uint16_t handle, const uint8_t *value,
    size_t len)
{
	uint8_t packet[2 + GATT_MAX_VALUE];
	struct hreport *r;
	size_t n;
	int i;

	for (i = 0; i < h->nreports; i++) {
		r = &h->reports[i];
		if (r->vh != handle)
			continue;
		if (!r->usable || r->type != HOGP_REPORT_INPUT)
			return;
		/* HOGP 4.8.1: the Report ID goes in front, if there is one */
		n = 0;
		packet[n++] = 0xa1;
		if (r->id != 0)
			packet[n++] = r->id;
		len = MIN(len, (size_t)GATT_MAX_VALUE);
		memcpy(&packet[n], value, len);
		h->ops->input(h->arg, packet, n + len);
		return;
	}
	/* Other handles, Boot reports among them, are ignored (HOGP 4.14) */
}

int
hogp_output(struct hogp *h, const uint8_t *packet, size_t len)
{
	struct hreport *r, *out = NULL;
	const uint8_t *data;
	int i, with_ids = 0;

	if (len < 2 || packet[0] != 0xa2)
		return (-1);
	for (i = 0; i < h->nreports; i++) {
		r = &h->reports[i];
		if (r->usable && r->type == HOGP_REPORT_OUTPUT && r->id != 0)
			with_ids = 1;
	}
	/* HOGP 4.8.1: the Report ID is removed before sending */
	data = with_ids ? packet + 2 : packet + 1;
	len -= with_ids ? 2 : 1;
	for (i = 0; i < h->nreports && out == NULL; i++) {
		r = &h->reports[i];
		if (r->usable && r->type == HOGP_REPORT_OUTPUT &&
		    (!with_ids || r->id == packet[1]))
			out = r;
	}
	if (out == NULL)
		return (-1);
	/* HIDS Table 2.5: Write Without Response is Data Output */
	if (out->props & GATT_PROP_WRITE_NO_RSP)
		return (gatt_write_cmd(h->gc, out->vh, data, len));
	return (gatt_write(h->gc, out->vh, data, len, NULL, NULL));
}
