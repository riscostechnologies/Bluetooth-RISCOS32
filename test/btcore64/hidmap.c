/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (C) RISC OS Technologies 2026 */
/*
 * Host checks for HID report-mode input (modules/network/bluetooth/c/
 * hid_report.c): a report descriptor in the style of a Logitech MX Master
 * (one mouse report with an ID, 16 buttons, 16-bit relative X and Y, an
 * 8-bit wheel and an AC Pan, plus vendor-defined HID++ reports that must be
 * ignored), a keyboard with report IDs, and the decoded reports reaching the
 * same sink as boot-protocol devices.
 *
 * The descriptors are written from the HID 1.11 item encoding and the Usage
 * Tables; they are modelled on the device, not copied from one.
 */
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "hid_input.h"
#include "hid_report.h"
#include "mxmap.h"

struct log {
	int keys[16], count, dx, dy, dz, dw;
	unsigned int extra;
};

static void on_key(void *c, int down, unsigned int key)
{
	struct log *l = c;
	if (l->count < 16) l->keys[l->count++] = down ? (int)key : -(int)key - 1;
}
static void on_pointer(void *c, int dx, int dy)
{
	struct log *l = c;
	l->dx += dx; l->dy += dy;
}
static void on_wheel(void *c, int dz, int dw, unsigned int extra)
{
	struct log *l = c;
	l->dz += dz; l->dw += dw; l->extra = extra;
}

static void parse(btv_hid_map *m, const uint8_t *d, size_t n, size_t piece)
{
	size_t i;
	btv_hid_map_init(m);
	for (i = 0; i < n; i += piece)
		btv_hid_map_feed(m, d + i, n - i < piece ? n - i : piece);
}

static void descriptor(void)
{
	btv_hid_map a, b, c;
	btv_hid_event e;
	uint8_t report[] = { 0x05, 0x00, 0xd4, 0xfe, 0xc8, 0x00, 0xff, 0x02 };

	printf("a mouse descriptor with report IDs\n");
	parse(&a, mouse_map, sizeof(mouse_map), sizeof(mouse_map));
	parse(&b, mouse_map, sizeof(mouse_map), 22);       /* a Report Map read */
	parse(&c, mouse_map, sizeof(mouse_map), 1);        /* worst case */
	CHECK("it holds a usable pointer", btv_hid_map_finish(&a) && a.has_pointer);
	CHECK("and no keyboard", !a.has_keyboard);
	CHECK("read in 22-octet pieces it parses the same",
	      btv_hid_map_finish(&b) && memcmp(a.fields, b.fields, sizeof(a.fields)) == 0 &&
	      a.fields_used == b.fields_used);
	CHECK("one octet at a time too", btv_hid_map_finish(&c) &&
	      memcmp(a.fields, c.fields, sizeof(a.fields)) == 0);
	CHECK("report 2 is wanted", btv_hid_map_wants(&a, 2));
	CHECK("the HID++ reports (0x10, 0x11) are not", !btv_hid_map_wants(&a, 0x10) &&
	      !btv_hid_map_wants(&a, 0x11));
	CHECK("nor the feature report (3)", !btv_hid_map_wants(&a, 3));
	CHECK("five fields: buttons, X, Y, wheel, pan", a.fields_used == 5);
	CHECK("the 16 buttons are one run of 16 bits at offset 0",
	      a.fields[0].kind == BTV_HIDF_BUTTONS && a.fields[0].count == 16 &&
	      a.fields[0].offset == 0 && a.fields[0].aux == 1);
	CHECK("X is 16 bits signed at 16, Y at 32",
	      a.fields[1].kind == BTV_HIDF_X && a.fields[1].size == 16 &&
	      a.fields[1].is_signed && a.fields[1].offset == 16 && a.fields[1].relative &&
	      a.fields[2].kind == BTV_HIDF_Y && a.fields[2].offset == 32);
	CHECK("the wheel is 8 bits at 48 and the pan 8 bits at 56",
	      a.fields[3].kind == BTV_HIDF_WHEEL && a.fields[3].size == 8 &&
	      a.fields[3].offset == 48 && a.fields[4].kind == BTV_HIDF_PAN &&
	      a.fields[4].offset == 56);

	CHECK("a report decodes", btv_hid_map_decode(&a, 2, report, sizeof(report), &e));
	CHECK("buttons 1 and 3 are down", e.buttons == 5u);
	CHECK("X is -300 and Y is 200 (16 bits, sign extended)", e.dx == -300 && e.dy == 200);
	CHECK("the wheel is -1 and the pan 2", e.wheel == -1 && e.pan == 2);
	CHECK("a short report decodes what it has (the rest reads as zero)",
	      btv_hid_map_decode(&a, 2, report, 4, &e) && e.dx == -300 && e.dy == 0);
	CHECK("another ID decodes nothing", !btv_hid_map_decode(&a, 0x10, report, 8, &e));
}

static void keyboard(void)
{
	btv_hid_map m;
	btv_hid_event e;
	/* left shift (bit 1), keys 'a' and 'b'. */
	uint8_t report[] = { 0x02, 0x00, 0x04, 0x05, 0, 0, 0, 0 };

	printf("a keyboard descriptor\n");
	parse(&m, keyboard_map, sizeof(keyboard_map), 22);
	CHECK("it holds a keyboard", btv_hid_map_finish(&m) && m.has_keyboard &&
	      !m.has_pointer);
	CHECK("report 1 is wanted", btv_hid_map_wants(&m, 1));
	CHECK("the LED output report is noticed", m.has_leds && m.led_id == 1);
	CHECK("the report decodes", btv_hid_map_decode(&m, 1, report, 8, &e));
	CHECK("left shift", e.modifiers == 0x02);
	CHECK("and keys a and b", e.keys[0] == 0x04 && e.keys[1] == 0x05 && e.keys[2] == 0);
	report[3] = 1;
	CHECK("an array rollover error is marked even after a normal key",
	      btv_hid_map_decode(&m, 1, report, sizeof report, &e) && e.key_error);
}

static void into_the_sink(void)
{
	btv_hid_map m;
	btv_hid_event e;
	btv_hid_mouse mouse;
	struct log l;
	btv_hid_sink sink;
	uint8_t press[] = { 0x05, 0x00, 0x0a, 0x00, 0x14, 0x00, 0x00, 0x00 };
	uint8_t up[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
	uint8_t scroll[] = { 0x18, 0x00, 0x00, 0x00, 0x00, 0x00, 0xfe, 0x01 };

	printf("decoded reports reach the pointer path\n");
	parse(&m, mouse_map, sizeof(mouse_map), 22);
	(void)btv_hid_map_finish(&m);
	btv_hid_mouse_init(&mouse);
	mouse.opt.accel = 0;           /* the arithmetic of feel.c is not under test here */
	memset(&l, 0, sizeof(l));
	sink.context = &l; sink.key = on_key; sink.pointer = on_pointer; sink.wheel = on_wheel;

	(void)btv_hid_map_decode(&m, 2, press, 8, &e);
	btv_hid_mouse_event(&mouse, e.buttons, e.dx, e.dy, e.wheel, e.pan, &sink);
	CHECK("movement: x right 10, y down 20 is RISC OS y -20", l.dx == 10 && l.dy == -20);
	CHECK("buttons 1 and 3: Select and Menu down",
	      l.count == 2 && l.keys[0] == BTV_KEY_LeftMouse && l.keys[1] == BTV_KEY_CentreMouse);
	memset(&l, 0, sizeof(l)); l.count = 0;
	(void)btv_hid_map_decode(&m, 2, up, 8, &e);
	btv_hid_mouse_event(&mouse, e.buttons, e.dx, e.dy, e.wheel, e.pan, &sink);
	CHECK("release: both up", l.count == 2 && l.keys[0] == -(int)BTV_KEY_LeftMouse - 1);
	memset(&l, 0, sizeof(l));
	(void)btv_hid_map_decode(&m, 2, scroll, 8, &e);
	btv_hid_mouse_event(&mouse, e.buttons, e.dx, e.dy, e.wheel, e.pan, &sink);
	CHECK("buttons 4 and 5 (back, forward) travel with the wheel call",
	      l.extra == 3u);
	CHECK("wheel -2 (towards the user) is +2 in the kernel's sense, pan 1",
	      l.dz == 2 && l.dw == 1);
	CHECK("no pointer movement", l.dx == 0 && l.dy == 0);
}

static void odd_descriptors(void)
{
	btv_hid_map m;
	static const uint8_t truncated[] = { 0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x95 };
	static const uint8_t boot_like[] = {
		0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x09, 0x01, 0xa1, 0x00,
		0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01,
		0x95, 0x03, 0x75, 0x01, 0x81, 0x02, 0x95, 0x01, 0x75, 0x05, 0x81, 0x01,
		0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x15, 0x81, 0x25, 0x7f,
		0x75, 0x08, 0x95, 0x02, 0x81, 0x06, 0xc0, 0xc0
	};
	static const uint8_t long_item[] = { 0xfe, 0x02, 0x10, 0xaa, 0xbb,
		0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x05, 0x09, 0x19, 0x01, 0x29, 0x01,
		0x95, 0x01, 0x75, 0x01, 0x81, 0x02, 0xc0 };

	printf("odd descriptors\n");
	parse(&m, truncated, sizeof(truncated), 4);
	CHECK("a descriptor cut off inside an item is not usable", !btv_hid_map_finish(&m));
	parse(&m, boot_like, sizeof(boot_like), 5);
	CHECK("a boot-style mouse without report IDs works",
	      btv_hid_map_finish(&m) && btv_hid_map_wants(&m, 0) && m.fields_used == 3);
	{
		btv_hid_event e;
		uint8_t r[] = { 0x01, 0x05, 0xfb };
		CHECK("and decodes", btv_hid_map_decode(&m, 0, r, 3, &e) &&
		      e.buttons == 1 && e.dx == 5 && e.dy == -5);
	}
	parse(&m, long_item, sizeof(long_item), 3);
	CHECK("a long item is skipped", btv_hid_map_finish(&m) && m.fields_used == 1);
	{
		uint8_t long255[3 + 255 + sizeof boot_like];
		uint8_t cut[sizeof boot_like + 5];
		uint8_t huge[sizeof boot_like + 10];
		btv_hid_map reference;
		memset(long255, 0x7f, sizeof long255);
		long255[0] = 0xfe; long255[1] = 0xff; long255[2] = 0x42;
		memcpy(long255 + 3 + 255, boot_like, sizeof boot_like);
		parse(&reference, boot_like, sizeof boot_like, 5);
		parse(&m, long255, sizeof long255, 1);
		CHECK("255-byte long item is skipped even when split byte by byte",
		      btv_hid_map_finish(&m) && m.fields_used == reference.fields_used &&
		      memcmp(m.fields, reference.fields, sizeof m.fields) == 0);
		memcpy(cut, boot_like, sizeof boot_like);
		memcpy(cut + sizeof boot_like, (const uint8_t[]){0xfe,4,0x42,1,2}, 5);
		parse(&m, cut, sizeof cut, 7);
		CHECK("truncated long item invalidates an otherwise usable map", !btv_hid_map_finish(&m));
		memcpy(huge, boot_like, sizeof boot_like);
		memcpy(huge + sizeof boot_like, (const uint8_t[]){0x76,0xff,0xff,0x96,0xff,0xff,0x81,1,0xc0,0xc0}, 10);
		parse(&m, huge, sizeof huge, 7);
		CHECK("report bit offsets cannot wrap", !btv_hid_map_finish(&m));
	}
	{
		static const uint8_t zero_size[] = {
			0x05,1,0x09,2,0xa1,1,0x09,0x30,0x15,0xff,
			0x75,0,0x95,1,0x81,6,0xc0
		};
		parse(&m, zero_size, sizeof zero_size, 3);
		CHECK("zero-bit axis does not create a usable pointer", !btv_hid_map_finish(&m));
	}
	btv_hid_map_init(&m);
	CHECK("an empty map has nothing", !btv_hid_map_finish(&m));
}


/* Descriptors of the kinds of device a person owns, driven report by report
 * through the same paths as a Bluetooth device: descriptor -> decoded event
 * -> RISC OS key numbers and pointer movement.
 *   - the boot keyboard and the boot mouse, exactly as HID 1.11 Appendix B
 *     prints them (B.1, B.2);
 *   - a three-button wheel mouse of the Microsoft kind (HID 1.11 7-bit-less
 *     form: three axes in one item, the usual descriptor of such mice);
 *   - a Logitech Unifying-style mouse: report ID 2, 16 buttons, two 12-bit
 *     axes, wheel and AC Pan (the structure Logitech's mice use);
 *   - an Apple-style keyboard: keys under report ID 1, the Fn key and the
 *     media keys under other IDs and a vendor page, which must not be taken
 *     for keys.
 * The first two are copied from the specification; the last two are built
 * from the published structure of those devices, not captured from them. */
static const uint8_t boot_keyboard[] = {
	0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7,
	0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01,
	0x75, 0x08, 0x81, 0x01, 0x95, 0x05, 0x75, 0x01, 0x05, 0x08, 0x19, 0x01,
	0x29, 0x05, 0x91, 0x02, 0x95, 0x01, 0x75, 0x03, 0x91, 0x01, 0x95, 0x06,
	0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x05, 0x07, 0x19, 0x00, 0x29, 0x65,
	0x81, 0x00, 0xc0
};
static const uint8_t boot_mouse[] = {
	0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x09, 0x01, 0xa1, 0x00, 0x05, 0x09,
	0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01,
	0x81, 0x02, 0x95, 0x01, 0x75, 0x05, 0x81, 0x01, 0x05, 0x01, 0x09, 0x30,
	0x09, 0x31, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x02, 0x81, 0x06,
	0xc0, 0xc0
};
static const uint8_t wheel_mouse[] = {
	0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x09, 0x01, 0xa1, 0x00, 0x05, 0x09,
	0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01,
	0x81, 0x02, 0x95, 0x01, 0x75, 0x05, 0x81, 0x03, 0x05, 0x01, 0x09, 0x30,
	0x09, 0x31, 0x09, 0x38, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x03,
	0x81, 0x06, 0xc0, 0xc0
};
static const uint8_t unifying_mouse[] = {
	0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x85, 0x02, 0x09, 0x01, 0xa1, 0x00,
	0x05, 0x09, 0x19, 0x01, 0x29, 0x10, 0x15, 0x00, 0x25, 0x01, 0x95, 0x10,
	0x75, 0x01, 0x81, 0x02, 0x05, 0x01, 0x16, 0x01, 0xf8, 0x26, 0xff, 0x07,
	0x75, 0x0c, 0x95, 0x02, 0x09, 0x30, 0x09, 0x31, 0x81, 0x06, 0x15, 0x81,
	0x25, 0x7f, 0x75, 0x08, 0x95, 0x01, 0x09, 0x38, 0x81, 0x06, 0x05, 0x0c,
	0x0a, 0x38, 0x02, 0x95, 0x01, 0x81, 0x06, 0xc0, 0xc0
};
static const uint8_t apple_keyboard[] = {
	/* Keyboard, ID 1: modifiers, reserved, LEDs, six keys. */
	0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x01, 0x05, 0x07, 0x19, 0xe0,
	0x29, 0xe7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
	0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x95, 0x05, 0x75, 0x01, 0x05, 0x08,
	0x19, 0x01, 0x29, 0x05, 0x91, 0x02, 0x95, 0x01, 0x75, 0x03, 0x91, 0x01,
	0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x26, 0xff, 0x00, 0x05, 0x07, 0x19,
	0x00, 0x2a, 0xff, 0x00, 0x81, 0x00, 0xc0,
	/* Fn / eject on a vendor page, ID 0x11: one bit and padding. */
	0x06, 0x00, 0xff, 0x09, 0x03, 0xa1, 0x01, 0x85, 0x11, 0x15, 0x00, 0x25,
	0x01, 0x75, 0x01, 0x95, 0x01, 0x09, 0x03, 0x81, 0x02, 0x75, 0x07, 0x95,
	0x01, 0x81, 0x03, 0xc0,
	/* Media keys, ID 0x12 (consumer page, bits). */
	0x05, 0x0c, 0x09, 0x01, 0xa1, 0x01, 0x85, 0x12, 0x15, 0x00, 0x25, 0x01,
	0x75, 0x01, 0x95, 0x04, 0x09, 0xb5, 0x09, 0xb6, 0x09, 0xcd, 0x09, 0xe2,
	0x81, 0x02, 0x75, 0x04, 0x95, 0x01, 0x81, 0x03, 0xc0
};

static void realistic(void)
{
	btv_hid_map m;
	btv_hid_event e;
	btv_hid_keyboard kb;
	btv_hid_mouse mouse;
	btv_hid_sink sink;
	struct log l;

	memset(&l, 0, sizeof l);
	sink.context = &l; sink.key = on_key; sink.pointer = on_pointer;
	sink.wheel = on_wheel; sink.launch = 0;

	printf("realistic descriptors: the boot keyboard (HID 1.11 B.1)\n");
	parse(&m, boot_keyboard, sizeof boot_keyboard, 22);
	CHECK("usable: a keyboard with LEDs and no report ID",
	      btv_hid_map_finish(&m) && m.has_keyboard && !m.has_pointer &&
	      m.has_leds && m.led_id == 0 && btv_hid_map_wants(&m, 0));
	btv_hid_keyboard_init(&kb);
	{
		/* Right shift (bit 5) and 'a' (4) and the right arrow (0x4f). */
		uint8_t down[8] = { 0x20, 0, 0x04, 0x4f, 0, 0, 0, 0 };
		uint8_t again[8] = { 0x20, 0, 0x4f, 0, 0, 0, 0, 0 };
		uint8_t up[8] = { 0 };

		CHECK("the report decodes", btv_hid_map_decode(&m, 0, down, 8, &e) &&
		      e.keyboard && e.modifiers == 0x20 && e.keys[0] == 0x04 &&
		      e.keys[1] == 0x4f);
		btv_hid_keyboard_report(&kb, down, 8, &sink);
		CHECK("RISC OS: right shift, A and cursor right go down, in that order",
		      l.count == 3 && l.keys[0] == BTV_KEY_ShiftRight &&
		      l.keys[1] == BTV_KEY_LetterA && l.keys[2] == BTV_KEY_CursorRight);
		l.count = 0;
		btv_hid_keyboard_report(&kb, again, 8, &sink);
		CHECK("A released while the arrow stays down: one key up, no repeat",
		      l.count == 1 && l.keys[0] == -(int)BTV_KEY_LetterA - 1);
		l.count = 0;
		btv_hid_keyboard_report(&kb, up, 8, &sink);
		CHECK("all up: the arrow and the shift are released",
		      l.count == 2 && l.keys[0] == -(int)BTV_KEY_ShiftRight - 1 &&
		      l.keys[1] == -(int)BTV_KEY_CursorRight - 1);
	}

	printf("realistic descriptors: the boot mouse (B.2) and a wheel mouse\n");
	memset(&l, 0, sizeof l);
	parse(&m, boot_mouse, sizeof boot_mouse, 22);
	{
		uint8_t r[3] = { 0x03, 0x05, 0xfb };
		CHECK("the boot mouse is a pointer", btv_hid_map_finish(&m) &&
		      m.has_pointer && btv_hid_map_decode(&m, 0, r, 3, &e) &&
		      e.buttons == 3 && e.dx == 5 && e.dy == -5 && e.wheel == 0);
	}
	parse(&m, wheel_mouse, sizeof wheel_mouse, 22);
	btv_hid_mouse_init(&mouse);
	mouse.opt.accel = 0;
	{
		uint8_t r[4] = { 0x05, 0x0a, 0x14, 0xff };

		CHECK("the wheel mouse: buttons 1 and 3, x 10, y 20, wheel -1",
		      btv_hid_map_finish(&m) && btv_hid_map_decode(&m, 0, r, 4, &e) &&
		      e.buttons == 5 && e.dx == 10 && e.dy == 20 && e.wheel == -1);
		btv_hid_mouse_event(&mouse, e.buttons, e.dx, e.dy, e.wheel, e.pan, &sink);
		CHECK("RISC OS: pointer right 10 and down 20, Select and Menu, wheel one notch",
		      l.dx == 10 && l.dy == -20 && l.dz == 1 &&
		      l.count == 2 && l.keys[0] == BTV_KEY_LeftMouse &&
		      l.keys[1] == BTV_KEY_CentreMouse);
	}

	printf("realistic descriptors: a Logitech Unifying-style mouse\n");
	memset(&l, 0, sizeof l);
	parse(&m, unifying_mouse, sizeof unifying_mouse, 22);
	{
		/* Buttons 1 and 2, X = -3 (12 bits: 0xffd), Y = +300 (0x12c),
		 * wheel +1, pan -1: the 12-bit pair is packed X low byte, then
		 * X high nibble with Y low nibble, then Y high byte. */
		uint8_t r[7] = { 0x03, 0x00, 0xfd, 0xcf, 0x12, 0x01, 0xff };

		CHECK("a usable pointer under report ID 2",
		      btv_hid_map_finish(&m) && m.has_pointer && btv_hid_map_wants(&m, 2) &&
		      !btv_hid_map_wants(&m, 0));
		CHECK("decodes 12-bit axes with sign: x -3, y 300",
		      btv_hid_map_decode(&m, 2, r, 7, &e) && e.buttons == 3 &&
		      e.dx == -3 && e.dy == 300 && e.wheel == 1 && e.pan == -1);
	}

	printf("realistic descriptors: an Apple-style keyboard\n");
	parse(&m, apple_keyboard, sizeof apple_keyboard, 22);
	{
		uint8_t keys[8] = { 0x08, 0, 0x2b, 0, 0, 0, 0, 0 };   /* GUI left, Tab */
		uint8_t fn[1] = { 0x01 };

		CHECK("keys are report ID 1", btv_hid_map_finish(&m) && m.has_keyboard &&
		      btv_hid_map_wants(&m, 1) && m.has_leds && m.led_id == 1);
		CHECK("the Fn key's vendor report is not taken for keys or a pointer",
		      !btv_hid_map_wants(&m, 0x11) &&
		      !(btv_hid_map_decode(&m, 0x11, fn, 1, &e)));
		CHECK("the keyboard report decodes: left GUI and Tab",
		      btv_hid_map_decode(&m, 1, keys, 8, &e) && e.modifiers == 0x08 &&
		      e.keys[0] == 0x2b);
		memset(&l, 0, sizeof l);
		btv_hid_keyboard_init(&kb);
		{
			uint8_t boot[8] = { e.modifiers, 0, e.keys[0], 0, 0, 0, 0, 0 };
			btv_hid_keyboard_report(&kb, boot, 8, &sink);
		}
		CHECK("RISC OS: the Windows key is the Acorn key, then Tab",
		      l.count == 2 && l.keys[0] == BTV_KEY_AcornLeft &&
		      l.keys[1] == BTV_KEY_Tab);
	}
}

static void bitmap_keyboard(void)
{
	static const uint8_t map[] = {
		0x05,0x01, 0x09,0x06, 0xa1,0x01,
		0x85,0x01, 0x05,0x07, 0x19,0xe0, 0x29,0xe7,
		0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x08, 0x81,0x02,
		0x85,0x02, 0x19,0x04, 0x29,0x83, 0x95,0x80, 0x81,0x02,
		0x85,0x03, 0x09,0x14, 0x95,0x01, 0x81,0x02,
		0x95,0x07, 0x81,0x01, 0xc0
	};
	btv_hid_map m;
	btv_hid_event e;
	btv_hid_keyboard kb;
	struct log l;
	btv_hid_sink sink;
	uint8_t mods[] = { 2 }, down[16] = { 0xff }, up[16] = { 0 }, other[] = { 1 };
	memset(&l, 0, sizeof l);
	memset(&sink, 0, sizeof sink);
	sink.context = &l; sink.key = on_key;
	btv_hid_keyboard_init(&kb);
	parse(&m, map, sizeof map, 3);
	CHECK("bitmap keyboard is usable", btv_hid_map_finish(&m) && m.has_keyboard &&
	      btv_hid_map_wants(&m, 1) && btv_hid_map_wants(&m, 2));
	CHECK("modifier-only report is identified", btv_hid_map_decode(&m, 1, mods, sizeof mods, &e) &&
	      e.has_modifiers && !e.has_keys && e.modifiers == 2);
	btv_hid_keyboard_bitmap(&kb, e.report_id, e.modifiers, e.has_modifiers, NULL, &sink);
	CHECK("modifier goes down", l.count == 1 && l.keys[0] == BTV_KEY_ShiftLeft);
	l.count = 0;
	CHECK("eight key bits decode without a six-key limit",
	      btv_hid_map_decode(&m, 2, down, sizeof down, &e) && e.has_keys &&
	      !e.has_modifiers && e.key_bits[0] == 0xf0 && e.key_bits[1] == 0x0f);
	btv_hid_keyboard_bitmap(&kb, e.report_id, e.modifiers, e.has_modifiers, e.key_bits, &sink);
	CHECK("all eight keys go down and modifier stays down", l.count == 8 && kb.last[0] == 2);
	btv_hid_keyboard_bitmap(&kb, e.report_id, e.modifiers, e.has_modifiers, e.key_bits, &sink);
	CHECK("repeated bitmap produces no extra transitions", l.count == 8);
	l.count = 0;
	CHECK("another report ID has its own key bitmap",
	      btv_hid_map_decode(&m, 3, other, sizeof other, &e) && e.has_keys);
	btv_hid_keyboard_bitmap(&kb, e.report_id, e.modifiers, e.has_modifiers, e.key_bits, &sink);
	CHECK("key from another report is pressed without releasing the first eight",
	      l.count == 1 && l.keys[0] == BTV_KEY_LetterQ);
	l.count = 0;
	CHECK("release bitmap decodes", btv_hid_map_decode(&m, 2, up, sizeof up, &e));
	btv_hid_keyboard_bitmap(&kb, e.report_id, e.modifiers, e.has_modifiers, e.key_bits, &sink);
	CHECK("all eight keys are released, leaving the other key and modifier down",
	      l.count == 8 && kb.last[0] == 2 &&
	      (kb.down[BTV_KEY_LetterQ >> 3] & (1u << (BTV_KEY_LetterQ & 7))) != 0);
	l.count = 0;
	other[0] = 0;
	btv_hid_map_decode(&m, 3, other, sizeof other, &e);
	btv_hid_keyboard_bitmap(&kb, e.report_id, e.modifiers, e.has_modifiers, e.key_bits, &sink);
	CHECK("the second report can release its key independently",
	      l.count == 1 && l.keys[0] == -(int)BTV_KEY_LetterQ - 1);
	l.count = 0;
	mods[0] = 0;
	btv_hid_map_decode(&m, 1, mods, sizeof mods, &e);
	btv_hid_keyboard_bitmap(&kb, e.report_id, e.modifiers, e.has_modifiers, NULL, &sink);
	CHECK("separate modifier report releases shift", l.count == 1 &&
	      l.keys[0] == -(int)BTV_KEY_ShiftLeft - 1);
}

/* Input reports for one mouse are independent state, not snapshots of every
 * button described by every other report ID. */
static void split_pointer(void)
{
    btv_hid_map m; btv_hid_event e; btv_hid_mouse mouse;
    struct log l; btv_hid_sink sink; uint8_t one=1,zero=0,move[]={10,0};
    uint32_t buttons; unsigned i;
    memset(&l,0,sizeof l);memset(&sink,0,sizeof sink);
    sink.context=&l;sink.key=on_key;sink.pointer=on_pointer;sink.wheel=on_wheel;
    parse(&m,split_mouse_map,sizeof split_mouse_map,1);btv_hid_mouse_init(&mouse);mouse.opt.accel=0;
    CHECK("split pointer descriptor is usable",btv_hid_map_finish(&m));
    CHECK("button report identifies its three button bits",
          btv_hid_map_decode(&m,1,&one,1,&e) && e.buttons==1 && e.button_mask==7);
    buttons=btv_hid_mouse_merge_buttons(&mouse,e.report_id,e.buttons,e.button_mask);
    btv_hid_mouse_event(&mouse,buttons,e.dx,e.dy,e.wheel,e.pan,&sink);
    CHECK("button press reaches the pointer sink",buttons==1 && l.count==1 && l.keys[0]==BTV_KEY_LeftMouse);
    CHECK("movement report contains no button fields",
          btv_hid_map_decode(&m,2,move,sizeof move,&e) && !e.button_mask && e.dx==10);
    buttons=btv_hid_mouse_merge_buttons(&mouse,e.report_id,e.buttons,e.button_mask);
    btv_hid_mouse_event(&mouse,buttons,e.dx,e.dy,e.wheel,e.pan,&sink);
    CHECK("movement does not release a separately reported button",buttons==1 && l.count==1 && l.dx==10);
    CHECK("truncated button report exposes no button bits",
          btv_hid_map_decode(&m,1,NULL,0,&e) && e.button_mask==0);
    buttons=btv_hid_mouse_merge_buttons(&mouse,e.report_id,e.buttons,e.button_mask);
    btv_hid_mouse_event(&mouse,buttons,e.dx,e.dy,e.wheel,e.pan,&sink);
    CHECK("truncated report cannot release a held button",buttons==1 && l.count==1);
    CHECK("additional report describes buttons four and five",
          btv_hid_map_decode(&m,3,&one,1,&e) && e.button_mask==0x18 && e.buttons==8);
    buttons=btv_hid_mouse_merge_buttons(&mouse,e.report_id,e.buttons,e.button_mask);
    btv_hid_mouse_event(&mouse,buttons,e.dx,e.dy,e.wheel,e.pan,&sink);
    CHECK("button states from different IDs are combined",buttons==9 && l.extra==1);
    CHECK("overlapping button report decodes",btv_hid_map_decode(&m,4,&one,1,&e));
    (void)btv_hid_mouse_merge_buttons(&mouse,e.report_id,e.buttons,e.button_mask);
    (void)btv_hid_map_decode(&m,1,&zero,1,&e);
    buttons=btv_hid_mouse_merge_buttons(&mouse,e.report_id,e.buttons,e.button_mask);
    btv_hid_mouse_event(&mouse,buttons,0,0,0,0,&sink);
    CHECK("overlap keeps the button held until both reports release it",buttons==9 && l.count==1);
    (void)btv_hid_map_decode(&m,4,&zero,1,&e);
    buttons=btv_hid_mouse_merge_buttons(&mouse,e.report_id,e.buttons,e.button_mask);
    btv_hid_mouse_event(&mouse,buttons,0,0,0,0,&sink);
    CHECK("last release is reported once",buttons==8 && l.count==2 && l.keys[1]==-(int)BTV_KEY_LeftMouse-1);
    btv_hid_mouse_release_all(&mouse,&sink);
    CHECK("disconnect clears extra buttons and remembered reports",l.extra==0 &&
          btv_hid_mouse_merge_buttons(&mouse,2,0,0)==0);
    for(i=0;i<8;i++) (void)btv_hid_mouse_merge_buttons(&mouse,(uint8_t)i,1u<<i,1u<<i);
    CHECK("report-slot overflow retains existing button state",
          btv_hid_mouse_merge_buttons(&mouse,8,0,1)==255);
    btv_hid_mouse_release_all(&mouse,&sink);
    CHECK("disconnect resets mapped-button state",mouse.down_mapped==0 &&
          btv_hid_mouse_merge_buttons(&mouse,1,0,0)==0);
    parse(&m,mouse_map,sizeof mouse_map,22);
    CHECK("partial multi-byte button report only updates available bits",
          btv_hid_map_decode(&m,2,&one,1,&e) && e.button_mask==0xff && e.buttons==1);
    {
        uint8_t full[]={0,1}, partial[]={0}, released[]={0,0};
        btv_hid_mouse_init(&mouse);
        (void)btv_hid_map_decode(&m,2,full,sizeof full,&e);
        CHECK("high button starts held",btv_hid_mouse_merge_buttons(&mouse,e.report_id,e.buttons,e.button_mask)==256);
        (void)btv_hid_map_decode(&m,2,partial,sizeof partial,&e);
        CHECK("short same-ID report preserves missing high buttons",
              btv_hid_mouse_merge_buttons(&mouse,e.report_id,e.buttons,e.button_mask)==256);
        (void)btv_hid_map_decode(&m,2,released,sizeof released,&e);
        CHECK("complete same-ID report releases high button",
              btv_hid_mouse_merge_buttons(&mouse,e.report_id,e.buttons,e.button_mask)==0);
    }
}

static void incomplete_keyboard_reports(void)
{
    btv_hid_map m; btv_hid_event e; btv_hid_keyboard kb;
    struct log l; btv_hid_sink sink;
    uint8_t full[]={2,0,4,5,0,0,0,0}, partial[]={0,0,4}, up[8]={0};
    uint8_t partial_axis[]={0,0,0xff}, full_axis[]={0,0,0xff,0xff};
    uint8_t mixed[]={1,1,1};
    memset(&l,0,sizeof l);memset(&sink,0,sizeof sink);sink.context=&l;sink.key=on_key;
    btv_hid_keyboard_init(&kb);parse(&m,keyboard_map,sizeof keyboard_map,5);
    CHECK("full keyboard report decodes",btv_hid_map_finish(&m) &&
          btv_hid_map_decode(&m,1,full,sizeof full,&e) && e.has_keys && e.has_modifiers);
    btv_hid_keyboard_bitmap(&kb,e.report_id,e.modifiers,e.has_modifiers,e.key_bits,&sink);
    CHECK("shift and both keys are pressed",l.count==3 && (kb.last[0]&2) &&
          (kb.down[BTV_KEY_LetterA>>3] & (1u<<(BTV_KEY_LetterA&7))) &&
          (kb.down[BTV_KEY_LetterB>>3] & (1u<<(BTV_KEY_LetterB&7))));
    l.count=0;
    CHECK("partial keyboard array is marked absent",
          btv_hid_map_decode(&m,1,partial,sizeof partial,&e) && e.has_modifiers && !e.has_keys);
    btv_hid_keyboard_bitmap(&kb,e.report_id,e.modifiers,e.has_modifiers,e.has_keys?e.key_bits:NULL,&sink);
    CHECK("complete modifier update is applied without releasing missing keys",
          l.count==1 && l.keys[0]==-(int)BTV_KEY_ShiftLeft-1 &&
          (kb.down[BTV_KEY_LetterA>>3] & (1u<<(BTV_KEY_LetterA&7))) &&
          (kb.down[BTV_KEY_LetterB>>3] & (1u<<(BTV_KEY_LetterB&7))));
    l.count=0;
    { uint8_t error_short[]={0,0,1};
      CHECK("rollover in a partial array is still reported",
            btv_hid_map_decode(&m,1,error_short,sizeof error_short,&e) && e.key_error && !e.has_keys); }
    CHECK("empty keyboard report has no complete groups",
          btv_hid_map_decode(&m,1,NULL,0,&e) && !e.has_modifiers && !e.has_keys);
    btv_hid_keyboard_bitmap(&kb,e.report_id,e.modifiers,e.has_modifiers,NULL,&sink);
    CHECK("empty report does not release keys",l.count==0);
    (void)btv_hid_map_decode(&m,1,up,sizeof up,&e);
    btv_hid_keyboard_bitmap(&kb,e.report_id,e.modifiers,e.has_modifiers,e.key_bits,&sink);
    CHECK("a complete key-up report releases both keys",l.count==2 &&
          !(kb.down[BTV_KEY_LetterA>>3] & (1u<<(BTV_KEY_LetterA&7))) &&
          !(kb.down[BTV_KEY_LetterB>>3] & (1u<<(BTV_KEY_LetterB&7))));
    btv_hid_map_init(&m);m.fields_used=4;m.has_keyboard=1;
    m.fields[0]=(btv_hid_field){.report_id=1,.kind=BTV_HIDF_MODIFIERS,.size=1,.count=1,.aux=1,.offset=0};
    m.fields[1]=(btv_hid_field){.report_id=1,.kind=BTV_HIDF_MODIFIERS,.size=1,.count=1,.aux=2,.offset=8};
    m.fields[2]=(btv_hid_field){.report_id=1,.kind=BTV_HIDF_KEY_BITS,.size=1,.count=1,.aux=4,.offset=16};
    m.fields[3]=(btv_hid_field){.report_id=1,.kind=BTV_HIDF_KEY_BITS,.size=1,.count=1,.aux=5,.offset=24};
    CHECK("one missing modifier field suppresses the modifier snapshot",
          btv_hid_map_decode(&m,1,mixed,1,&e) && !e.has_modifiers && !e.has_keys);
    CHECK("all modifiers can update while some key fields are missing",
          btv_hid_map_decode(&m,1,mixed,sizeof mixed,&e) && e.has_modifiers && e.modifiers==6 && !e.has_keys);
    parse(&m,mouse_map,sizeof mouse_map,22);
    CHECK("partial signed axis does not create motion",
          btv_hid_map_decode(&m,2,partial_axis,sizeof partial_axis,&e) && e.dx==0);
    CHECK("complete signed axis still decodes",
          btv_hid_map_decode(&m,2,full_axis,sizeof full_axis,&e) && e.dx==-1);
    CHECK("NULL data with nonzero length is rejected",!btv_hid_map_decode(&m,2,NULL,1,&e));
    {
        uint8_t unaligned[]={0x80,0x81,0x01};
        btv_hid_map_init(&m);m.fields_used=2;m.has_keyboard=1;
        m.fields[0]=(btv_hid_field){.report_id=7,.kind=BTV_HIDF_MODIFIERS,.size=1,.count=2,.aux=0,.offset=7};
        m.fields[1]=(btv_hid_field){.report_id=7,.kind=BTV_HIDF_KEY_BITS,.size=1,.count=2,.aux=4,.offset=15};
        CHECK("modifier crossing a byte boundary is not partly applied",
              btv_hid_map_decode(&m,7,unaligned,1,&e) && !e.has_modifiers && !e.has_keys);
        CHECK("complete unaligned modifiers do not expose a partial key bitmap",
              btv_hid_map_decode(&m,7,unaligned,2,&e) && e.has_modifiers && e.modifiers==3 && !e.has_keys);
        CHECK("unaligned keyboard fields decode when all bits arrive",
              btv_hid_map_decode(&m,7,unaligned,3,&e) && e.has_keys &&
              e.has_modifiers && (e.key_bits[0]&0x30)==0x30);
    }
}

int main(void)
{
	descriptor();
	split_pointer();
	incomplete_keyboard_reports();
	realistic();
	keyboard();
	into_the_sink();
	odd_descriptors();
	bitmap_keyboard();
	return check_summary("hidmap");
}
