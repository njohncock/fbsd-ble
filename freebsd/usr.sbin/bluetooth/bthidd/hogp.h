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
 * HID over GATT, the Report Host's side (design D6), on gatt.c.
 *
 * hogp_start() runs what HOGP v1.2 Section 4 asks of a Report Host after
 * each connection: discover the HID, Device Information and Battery
 * services and their characteristics; the descriptors of every Report
 * and of the Report Map; read the Report References, HID Information and
 * PnP ID; and enable notifications on every Input Report.  Then each
 * notification of an Input Report becomes the DATA packet of classic HID
 * (0xa1, Report ID, report), so bthidd's hid_interrupt() handles LE and
 * classic devices alike (HOGP Section 4.8.1); hogp_output() does the
 * reverse for output reports (0xa2, Report ID, report).
 *
 * Only the first HID Service of a device is used.
 */

#ifndef _HOGP_H_
#define _HOGP_H_

#include <stddef.h>
#include <stdint.h>

#include "gatt.h"

#define	HOGP_ERR_NO_HID_SERVICE	(-10)	/* the device has no HID Service */
#define	HOGP_ERR_NO_REPORTS	(-11)	/* nor usable Input Reports */

#define	HOGP_MAX_REPORTS	32

/* Report Type, HIDS Table 2.7 */
#define	HOGP_REPORT_INPUT	0x01
#define	HOGP_REPORT_OUTPUT	0x02
#define	HOGP_REPORT_FEATURE	0x03

/* HID Information flags, HIDS Table 2.16 */
#define	HOGP_FLAG_REMOTE_WAKE		0x01
#define	HOGP_FLAG_NORMALLY_CONNECTABLE	0x02

struct hogp;

struct hogp_info {
	int		have_pnp;	/* PnP ID, DIS (HOGP 4.16) */
	uint8_t		vendor_id_source;
	uint16_t	vendor_id;
	uint16_t	product_id;
	uint16_t	version;
	uint16_t	bcd_hid;	/* HID Information */
	uint8_t		country_code;
	uint8_t		flags;
	int		nservices;	/* HID Services found */
	int		have_battery;	/* a Battery Service */
	int		ninput;		/* Input Reports enabled */
	int		noutput;
	const uint8_t	*report_map;	/* if asked for, else NULL */
	size_t		report_map_len;
};

struct hogp_ops {
	/* Setup is over: 0, or an error (gatt.h, an ATT code, HOGP_ERR_*) */
	void	(*ready)(void *arg, int error);
	/* An Input Report as a classic HID DATA packet */
	void	(*input)(void *arg, const uint8_t *packet, size_t len);
};

struct hogp	*hogp_new(struct gatt_client *gc, const struct hogp_ops *ops,
		    void *arg, int read_report_map);
void		 hogp_free(struct hogp *h);
int		 hogp_start(struct hogp *h);
const struct hogp_info *hogp_info(const struct hogp *h);

/* Give every notification and indication from gatt.c to this. */
void		 hogp_value(struct hogp *h, uint16_t handle,
		    const uint8_t *value, size_t len);

/* An output report as a classic DATA packet: 0xa2[, Report ID], data */
int		 hogp_output(struct hogp *h, const uint8_t *packet, size_t len);

#endif /* !_HOGP_H_ */
