/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (C) RISC OS Technologies 2026 */
/*
 * Host checks for what classic HID needs beyond boot reports: the SDP
 * client that fetches a device's record (with continuation), the record's
 * HID descriptor (hid_sdp.c), consumer keys and game controllers in a
 * report descriptor (hid_extras.c), and the controller's keys (hid_pad.c).
 *
 * The descriptors are written here from the USB HID 1.11 item encoding and
 * the HID Usage Tables (as mxmap.h's are), not copied from a device; the
 * SDP record from the Bluetooth HID Profile 1.1.1 attribute list.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bt_sdpc.h"
#include "check.h"
#include "hid_extras.h"
#include "hid_pad.h"
#include "hid_sdp.h"
#include "hidtest.h"

/* ---- the controller's keys ---- */
struct keylog { int log[40]; int n; };
static void on_key(void *c, int down, unsigned int key)
{
	struct keylog *l = c;

	if (l->n < 40) l->log[l->n++] = down ? (int)key : -(int)key - 1;
}

static void parse(const uint8_t *d, size_t n, btv_hid_extras *x)
{
	btv_hid_extras_parser p;
	size_t i;

	btv_hid_extras_init(x, &p);
	/* In pieces of 22, as a Report Map is read. */
	for (i = 0; i < n; i += 22)
		btv_hid_extras_feed(x, &p, d + i, n - i < 22 ? n - i : 22);
}

static void consumer(void)
{
	btv_hid_extras x;
	btv_hid_extra_event e;
	static const uint8_t r_array[] = { 0xe9, 0x00 };          /* Volume Increment */
	static const uint8_t r_bits[] = { 0x0a };                 /* down and play/pause */
	static const uint8_t split[] = {
		0x05,0x0c,0x09,0x01,0xa1,0x01,0x85,0x03,
		0x15,0,0x25,1,0x75,1,0x95,1,
		0x09,0xe9,0x81,2,0x09,0xea,0x81,2,
		0x95,2,0x81,1,0x95,1,
		0x09,0xe2,0x81,2,0x09,0xcd,0x81,2,0xc0
	};
	static const uint8_t split_report[] = { 0x22 };
	/* Twelve distinct usages in one Input item, as a multimedia keyboard can
	 * describe them. The second byte exercises controls beyond the old limit. */
	static const uint8_t wide_report[] = { 0x01, 0x09 };
	static const uint8_t wide_adjacent[] = {
		0x05,0x0c,0x09,1,0xa1,1,0x85,2,0x15,0,0x25,1,0x75,1,
		0x95,2,0x09,0xea,0x09,0xcd,0x81,2,
		0x95,10,0x19,0xe0,0x29,0xe9,0x81,2,0xc0
	};

	printf("consumer keys\n");
	parse(consumer_array, sizeof consumer_array, &x);
	CHECK("an array of 16-bit usages is found (report 2)",
	      x.consumer_used == 1 && x.consumer[0].kind == BTV_XC_ARRAY &&
	      x.consumer[0].id == 2 && x.consumer[0].size == 16);
	CHECK("it is wanted for report 2 and not 1", btv_hid_extras_wants(&x, 2) &&
	      !btv_hid_extras_wants(&x, 1));
	CHECK("a report with Volume Increment (0xE9)",
	      btv_hid_extras_decode(&x, 2, r_array, sizeof r_array, &e) &&
	      e.consumer && e.consumer_count == 1 && e.consumer_usage[0] == 0xe9);
	CHECK("an incomplete consumer array is known but does not release keys",
	      btv_hid_extras_decode(&x, 2, r_array, 1, &e) && !e.consumer && !e.pad);
	CHECK("an empty known report is handled without reading a null payload",
	      btv_hid_extras_decode(&x, 2, NULL, 0, &e) && !e.consumer && !e.pad);
	CHECK("a report with no key down has none",
	      btv_hid_extras_decode(&x, 2, (const uint8_t *)"\0\0", 2, &e) &&
	      e.consumer_count == 0);
	parse(consumer_bits, sizeof consumer_bits, &x);
	CHECK("bits for four usages are found (report 3)",
	      x.consumer[0].kind == BTV_XC_BITS && x.consumer[0].count == 4 &&
	      x.consumer[0].usage[0] == 0xe9 && x.consumer[0].usage[3] == 0xcd);
	CHECK("bits 1 and 3 down are Volume Decrement and Play/Pause",
	      btv_hid_extras_decode(&x, 3, r_bits, sizeof r_bits, &e) &&
	      e.consumer_count == 2 && e.consumer_usage[0] == 0xea &&
	      e.consumer_usage[1] == 0xcd);
	parse(split, sizeof split, &x);
	CHECK("individual consumer inputs are grouped across padding",
	      x.consumer_used == 2 && x.consumer[0].count == 2 && x.consumer[1].count == 2);
	CHECK("both separated groups on the same report decode",
	      btv_hid_extras_decode(&x, 3, split_report, sizeof split_report, &e) &&
	      e.consumer_count == 2 && e.consumer_usage[0] == 0xea && e.consumer_usage[1] == 0xcd);
	parse(consumer_wide, sizeof consumer_wide, &x);
	CHECK("twelve consumer bits fit into the existing two layouts",
	      x.consumer_used == 2 && x.consumer[0].count == 8 &&
	      x.consumer[1].count == 4 && x.consumer[1].offset == 8 &&
	      x.consumer[1].usage[0] == 0xe9 && x.consumer[1].usage[3] == 0xe2);
	CHECK("controls on both sides of the byte boundary decode distinctly",
	      btv_hid_extras_decode(&x, 2, wide_report, sizeof wide_report, &e) &&
	      e.consumer_count == 3 && e.consumer_usage[0] == 0xcd &&
	      e.consumer_usage[1] == 0xe9 && e.consumer_usage[2] == 0xe2);
	CHECK("a truncated multi-layout consumer bitmap preserves the group",
	      btv_hid_extras_decode(&x, 2, wide_report, 1, &e) && !e.consumer);
	parse(wide_adjacent, sizeof wide_adjacent, &x);
	CHECK("a long adjacent item fills the first slot then continues in the second",
	      x.consumer_used == 2 && x.consumer[0].count == 8 &&
	      x.consumer[1].count == 4 && x.consumer[1].usage[0] == 0xe6 &&
	      x.consumer[1].usage[3] == 0xe9);
	CHECK("a pointer or keyboard map has none", ({
		btv_hid_extras y;
		static const uint8_t kbd[] = { 0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x05, 0x07,
			0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08,
			0x81, 0x02, 0xc0 };
		parse(kbd, sizeof kbd, &y);
		y.consumer_used == 0 && !y.pad_used;
	}));
}

static void pad(void)
{
	btv_hid_extras x;
	btv_hid_extra_event e;
	btv_hid_pad p;
	btv_hid_sink sink;
	struct keylog log;
	/* id 1; X = 0xFFFF, Y = 0x8000 (centred); hat nibble 3 (right) + 4 spare;
	 * buttons 1 and 3 (bits 0 and 2), 6 spare. */
	static const uint8_t report[] = { 0xff, 0xff, 0x00, 0x80, 0x03, 0x05, 0x00 };
	static const uint8_t centred[] = { 0x00, 0x80, 0x00, 0x80, 0x0f, 0x00, 0x00 };

	printf("game controller\n");
	parse(gamepad, sizeof gamepad, &x);
	CHECK("a game pad is found: report 1, two axes, a hat, ten buttons",
	      x.pad_used && x.pad_id == 1 && x.axis[0].used && x.axis[1].used &&
	      x.hat.used && x.pad_buttons == 10 && x.pad_application == 5);
	CHECK("the axes are 16 bits wide, unsigned", x.axis[0].size == 16 &&
	      x.axis[0].minimum == 0 && x.axis[0].maximum == 65535);
	CHECK("report 1 is wanted", btv_hid_extras_wants(&x, 1));
	CHECK("a report decodes", btv_hid_extras_decode(&x, 1, report, sizeof report, &e) &&
	      e.pad);
	{
		size_t length;
		int safe=1;
		for (length=0;length<sizeof report;++length)
			if (!btv_hid_extras_decode(&x,1,report,length,&e) || e.pad) safe=0;
		CHECK("every truncated game-controller report preserves the whole state",safe);
		(void)btv_hid_extras_decode(&x,1,report,sizeof report,&e);
	}
	CHECK("X full right, Y centred", e.axis[0] == 32767 && e.axis[1] > -2 && e.axis[1] < 2);
	CHECK("the hat is right (3)", e.hat == 3);
	CHECK("buttons 1 and 3", e.pad_buttons == 5);
	CHECK("a centred report: axes near zero, no hat, no buttons",
	      btv_hid_extras_decode(&x, 1, centred, sizeof centred, &e) &&
	      e.axis[0] > -2 && e.axis[0] < 2 && e.hat == 0 && e.pad_buttons == 0);

	memset(&log, 0, sizeof log);
	memset(&sink, 0, sizeof sink);
	sink.context = &log;
	sink.key = on_key;
	btv_hid_pad_init(&p);
	(void)btv_hid_extras_decode(&x, 1, report, sizeof report, &e);
	btv_hid_pad_event(&p, &e, &sink);
	CHECK("stick right + hat right + buttons 1 and 3: cursor right, Return, Space",
	      log.n == 3 && log.log[0] == BTV_KEY_CursorRight && log.log[1] == BTV_KEY_Return &&
	      log.log[2] == BTV_KEY_Space);
	log.n = 0;
	(void)btv_hid_extras_decode(&x, 1, report, 1, &e);
	btv_hid_pad_event(&p, &e, &sink);
	CHECK("a short report emits no phantom key transitions", log.n == 0 && p.held != 0);
	(void)btv_hid_extras_decode(&x, 1, report, sizeof report, &e);
	btv_hid_pad_event(&p, &e, &sink);
	CHECK("the same report again: nothing new", log.n == 0);
	(void)btv_hid_extras_decode(&x, 1, centred, sizeof centred, &e);
	btv_hid_pad_event(&p, &e, &sink);
	CHECK("centred: all three released", log.n == 3 &&
	      log.log[0] == -BTV_KEY_CursorRight - 1);
	log.n = 0;
	{
		/* The stick a little to the left, within the dead zone, then past it. */
		btv_hid_extra_event s;

		memset(&s, 0, sizeof s);
		s.pad = 1;
		s.axis[0] = -9000;
		btv_hid_pad_event(&p, &s, &sink);
		CHECK("a small push is ignored", log.n == 0);
		s.axis[0] = -20000;
		btv_hid_pad_event(&p, &s, &sink);
		CHECK("a firm push is cursor left", log.n == 1 && log.log[0] == BTV_KEY_CursorLeft);
		s.axis[0] = -12000;
		btv_hid_pad_event(&p, &s, &sink);
		CHECK("easing off keeps it held (hysteresis)", log.n == 1);
		s.axis[0] = -5000;
		btv_hid_pad_event(&p, &s, &sink);
		CHECK("and letting go releases it", log.n == 2 && log.log[1] == -BTV_KEY_CursorLeft - 1);
		s.axis[1] = 30000;
		btv_hid_pad_event(&p, &s, &sink);
		CHECK("stick down is cursor down", log.log[log.n - 1] == BTV_KEY_CursorDown);
		btv_hid_pad_release_all(&p, &sink);
		CHECK("release_all lets everything go", log.log[log.n - 1] == -BTV_KEY_CursorDown - 1);
	}
}

static void mixed_short_reports(void)
{
	btv_hid_extras x;
	btv_hid_extra_event e;
	uint8_t report[]={0xe9,0xff};
	memset(&x,0,sizeof x);
	x.consumer_used=1; x.consumer[0].id=4; x.consumer[0].kind=BTV_XC_ARRAY;
	x.consumer[0].size=8; x.consumer[0].count=1; x.consumer[0].offset=0;
	x.pad_used=1; x.pad_id=4; x.axis[0].used=1; x.axis[0].size=8;
	x.axis[0].minimum=0; x.axis[0].maximum=255; x.axis[0].offset=8;
	CHECK("a complete consumer group survives an incomplete pad group",
	      btv_hid_extras_decode(&x,4,report,1,&e) && e.consumer &&
	      e.consumer_count==1 && e.consumer_usage[0]==0xe9 && !e.pad);
	x.consumer[0].offset=8; x.axis[0].offset=0;
	CHECK("a complete pad group survives an incomplete consumer group",
	      btv_hid_extras_decode(&x,4,report,1,&e) && !e.consumer && e.pad);
	CHECK("null data with nonzero length is rejected",
	      !btv_hid_extras_decode(&x,4,NULL,1,&e));
}

static void axis_ranges(void)
{
	static const uint8_t u8[] = {
		0x05,1,0x09,5,0xa1,1,0x09,0x30,0x15,0,0x25,0xff,
		0x75,8,0x95,1,0x81,2,0xc0
	};
	static const uint8_t u16[] = {
		0x05,1,0x09,5,0xa1,1,0x09,0x30,0x15,0,0x26,0xff,0xff,
		0x75,16,0x95,1,0x81,2,0xc0
	};
	static const uint8_t s32[] = {
		0x05,1,0x09,5,0xa1,1,0x09,0x30,0x17,0,0,0,0x80,
		0x27,0xff,0xff,0xff,0x7f,0x75,32,0x95,1,0x81,2,0xc0
	};
	static const uint8_t u32[] = {
		0x05,1,0x09,5,0xa1,1,0x09,0x30,0x15,0,
		0x27,0xff,0xff,0xff,0xff,0x75,32,0x95,1,0x81,2,0xc0
	};
	btv_hid_extras x;
	btv_hid_extra_event e;
	uint8_t r[4] = {0,0,0,0};
	parse(u8, sizeof u8, &x);
	CHECK("one-byte unsigned maximum is 255", x.axis[0].used && x.axis[0].maximum == 255);
	CHECK("unsigned 8-bit low maps left", btv_hid_extras_decode(&x, 0, r, 1, &e) && e.axis[0] == -32768);
	r[0] = 0x80;
	CHECK("unsigned 8-bit midpoint maps near centre", btv_hid_extras_decode(&x, 0, r, 1, &e) && e.axis[0] >= 0 && e.axis[0] < 256);
	r[0] = 0xff;
	CHECK("unsigned 8-bit high maps right", btv_hid_extras_decode(&x, 0, r, 1, &e) && e.axis[0] == 32767);
	{
		btv_hid_pad pad;
		btv_hid_sink sink;
		struct keylog log;
		memset(&log, 0, sizeof log); memset(&sink, 0, sizeof sink);
		sink.context = &log; sink.key = on_key;
		btv_hid_pad_init(&pad);
		btv_hid_pad_event(&pad, &e, &sink);
		CHECK("unsigned controller axis reaches the cursor keys",
		      log.n == 1 && log.log[0] == BTV_KEY_CursorRight);
	}
	parse(u16, sizeof u16, &x);
	CHECK("two-byte unsigned maximum is 65535", x.axis[0].maximum == 65535);
	r[1] = 0xff;
	CHECK("unsigned 16-bit high maps right", btv_hid_extras_decode(&x, 0, r, 2, &e) && e.axis[0] == 32767);
	parse(s32, sizeof s32, &x);
	memset(r, 0, sizeof r); r[3] = 0x80;
	CHECK("signed 32-bit low maps left", btv_hid_extras_decode(&x, 0, r, 4, &e) && e.axis[0] == -32768);
	r[0] = r[1] = r[2] = 0xff; r[3] = 0x7f;
	CHECK("signed 32-bit high maps right without subtraction overflow",
	      btv_hid_extras_decode(&x, 0, r, 4, &e) && e.axis[0] == 32767);
	parse(u32, sizeof u32, &x);
	memset(r, 0, sizeof r);
	CHECK("unsigned 32-bit low maps left", btv_hid_extras_decode(&x, 0, r, 4, &e) && e.axis[0] == -32768);
	memset(r, 0xff, sizeof r);
	CHECK("unsigned 32-bit maximum maps right", btv_hid_extras_decode(&x, 0, r, 4, &e) && e.axis[0] == 32767);
}

static void long_and_invalid_items(void)
{
	uint8_t long255[3 + 255 + sizeof gamepad];
	uint8_t cut[sizeof consumer_bits + 5];
	uint8_t huge[sizeof gamepad + 8];
	btv_hid_extras x;
	btv_hid_extras_parser p;
	size_t i;
	memset(long255, 0x7f, sizeof long255);
	long255[0] = 0xfe; long255[1] = 0xff; long255[2] = 0x42;
	memcpy(long255 + 3 + 255, gamepad, sizeof gamepad);
	btv_hid_extras_init(&x, &p);
	for (i = 0; i < sizeof long255; ++i) btv_hid_extras_feed(&x, &p, long255 + i, 1);
	CHECK("extras skip a 255-byte long item in pieces",
	      btv_hid_extras_finish(&x, &p) && x.pad_used && x.axis[0].used);
	memcpy(cut, consumer_bits, sizeof consumer_bits);
	memcpy(cut + sizeof consumer_bits, (const uint8_t[]){0xfe,4,0x42,1,2}, 5);
	btv_hid_extras_init(&x, &p);
	btv_hid_extras_feed(&x, &p, cut, sizeof cut);
	CHECK("extras reject truncated long items", !btv_hid_extras_finish(&x, &p));
	memcpy(huge, gamepad, sizeof gamepad);
	memcpy(huge + sizeof gamepad, (const uint8_t[]){0x76,0xff,0xff,0x96,0xff,0xff,0x81,1}, 8);
	btv_hid_extras_init(&x, &p);
	btv_hid_extras_feed(&x, &p, huge, sizeof huge);
	CHECK("extras reject report bit-offset overflow", !btv_hid_extras_finish(&x, &p));
}

static void sdp(void)
{
	btp_sdpc c;
	btv_hid_sdp_info info;
	uint8_t req[64], resp[300];
	static const uint16_t attrs[] = { 0x0202, 0x0205, 0x0206, 0x020e };
	size_t n, got, bytes = 0;
	const uint8_t *result;
	unsigned int rounds = 0;
	int r = 0;

	printf("SDP: the HID record, with continuation\n");
	{
		static uint8_t both[400];

		memcpy(both, consumer_array, sizeof consumer_array);
		memcpy(both + sizeof consumer_array, gamepad, sizeof gamepad);
		build_record_for(both, sizeof consumer_array + sizeof gamepad);
	}
	btp_sdpc_start(&c, 0x1124, attrs, 4, 0x0100);
	while (c.state == BTP_SDPC_SEND && rounds < 20) {
		n = btp_sdpc_request(&c, req, sizeof req, 1000 + rounds);
		CHECK("a request goes out", n > 0);
		if (rounds == 0)
			CHECK("the first is ServiceSearchAttribute for UUID 0x1124, with no continuation",
			      req[0] == 0x06 && req[5] == 0x35 && req[6] == 3 && req[8] == 0x11 &&
			      req[9] == 0x24 && req[n - 1] == 0);
		got = sdp_server_reply(req, 40, resp);
		r = btp_sdpc_response(&c, resp, got);
		rounds++;
	}
	CHECK("the record arrives in several pieces", rounds == 4 && r == 1 && c.state == BTP_SDPC_DONE);
	result = btp_sdpc_result(&c, &bytes);
	CHECK("whole and identical", result != 0 && bytes == record_bytes &&
	      memcmp(result, record, record_bytes) == 0);
	CHECK("the parser finds the descriptor", btv_hid_sdp_parse(result, bytes, &info) == 1 &&
	      info.descriptor_bytes == sizeof consumer_array + sizeof gamepad &&
	      memcmp(info.descriptor, consumer_array, sizeof consumer_array) == 0);
	CHECK("and: not a boot device, subclass 0x40, reconnects itself",
	      info.boot_known && !info.boot_device && info.subclass_known &&
	      info.subclass == 0x40 && info.reconnect_known && info.reconnect_initiate);
	{
		btv_hid_extras x;

		parse(info.descriptor, info.descriptor_bytes, &x);
		CHECK("and the descriptor read from it has both parts",
		      x.consumer_used == 1 && x.pad_used);
	}
	/* Damage. */
	CHECK("a truncated result is refused", btv_hid_sdp_parse(record, record_bytes - 3, &info) == -1);
	{
		uint8_t empty[] = { 0x35, 0x00 };

		CHECK("no records is not an error, and finds nothing",
		      btv_hid_sdp_parse(empty, 2, &info) == 0);
	}
	{
		btp_sdpc d;

		btp_sdpc_start(&d, 0x1124, attrs, 4, 7);
		(void)btp_sdpc_request(&d, req, sizeof req, 0);
		resp[0] = 0x01; resp[1] = 0; resp[2] = 7; resp[3] = 0; resp[4] = 2;
		resp[5] = 0; resp[6] = 3;
		CHECK("an error response fails the search", btp_sdpc_response(&d, resp, 7) == -1 &&
		      d.state == BTP_SDPC_FAILED);
		btp_sdpc_start(&d, 0x1124, attrs, 4, 7);
		(void)btp_sdpc_request(&d, req, sizeof req, 100);
		btp_sdpc_tick(&d, 100 + 1999, 2000);
		CHECK("a search waits for its answer", d.state == BTP_SDPC_WAIT);
		btp_sdpc_tick(&d, 100 + 2000, 2000);
		CHECK("and gives up", d.state == BTP_SDPC_FAILED);
		btp_sdpc_start(&d, 0x1124, attrs, 4, 7);
		(void)btp_sdpc_request(&d, req, sizeof req, 0);
		got = sdp_server_reply(req, 100, resp);
		resp[2] = 9;
		CHECK("a response to another transaction is not taken", btp_sdpc_response(&d, resp, got) == 0 &&
		      d.state == BTP_SDPC_WAIT);
	}
}

int main(void)
{
	consumer();
	pad();
	mixed_short_reports();
	axis_ranges();
	long_and_invalid_items();
	sdp();
	return check_summary("hidx");
}
