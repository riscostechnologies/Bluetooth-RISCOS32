/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (C) RISC OS Technologies 2026 */
/* Host checks for the UART transport's pure half (c/btuartcalc): H4
 * framing, the 16550 divisor, Broadcom's baud command and the .hcd patch
 * file reader. */
#include <stdio.h>
#include <string.h>
#include "check.h"
#include "btuartcalc.h"
#include "usb_service.h"

static int feed(struct h4_rx *p, const uint8_t *d, size_t n)
{
    size_t i;
    int packets = 0;
    for (i = 0; i < n; ++i) packets += h4_rx_byte(p, d[i]);
    return packets;
}

/* Service_USB records for a conventional HCI interface, optionally with
 * a zero-bandwidth voice alternate. No physical controller is needed. */
static void usb_checks(void)
{
    static const uint8_t config[] = {
        9, 2, 39, 0, 1, 1, 0, 0x80, 50,
        9, 4, 0, 0, 3, 0xe0, 1, 1, 0,
        7, 5, 0x81, 3, 16, 0, 1,
        7, 5, 0x82, 2, 64, 0, 0,
        7, 5, 0x02, 2, 64, 0, 0
    };
    static const uint8_t voice[] = {
        9, 4, 1, 0, 2, 0xe0, 1, 1, 0,
        7, 5, 0x83, 1, 0, 0, 1,
        7, 5, 0x03, 1, 0, 0, 1
    };
    uint8_t record[160] = {0};
    uint8_t *dev = record + 32, *cfg = dev + 18;
    btv_usb_device result, unchanged;
    btv_usb_endpoints ep;
    size_t bytes = 32 + 18 + sizeof config;
    record[0] = (uint8_t)bytes; record[2] = 32;
    memcpy(record + 4, "USB123", 7);
    record[24] = 1; record[25] = 2; record[28] = 2;
    dev[0] = 18; dev[1] = 1; dev[4] = 0xe0; dev[5] = 1; dev[6] = 1;
    dev[8] = 0x57; dev[9] = 0x23; dev[10] = 4; dev[11] = 6;
    memcpy(cfg, config, sizeof config);
    memset(&result, 0, sizeof result);
    CHECK("HCI-only controller is accepted", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_READY);
    CHECK("HCI endpoints retained without SCO", result.endpoints.event_in == 0x81 &&
          result.endpoints.acl_in == 0x82 && result.endpoints.acl_out == 2 &&
          result.endpoints.sco_in == 0 && result.endpoints.sco_out == 0);
    memset(&result, 0xa5, sizeof result); unchanged = result;
    CHECK("missing active voice alternate remains unsupported", btv_usb_service_decode(record, bytes, 1, &result) == BTV_USB_UNSUPPORTED);
    CHECK("failed selection leaves output untouched", memcmp(&result, &unchanged, sizeof result) == 0);
    dev[4] = dev[5] = dev[6] = 0;
    CHECK("interface-class Bluetooth controller accepted", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_READY);
    cfg[14] = 0xff;
    CHECK("non-Bluetooth interface not mistaken for controller", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_UNSUPPORTED);
    cfg[14] = 0xe0;
    dev[4] = 0xff;
    CHECK("vendor-specific device class remains unsupported", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_UNSUPPORTED);
    dev[4] = 0xe0; dev[5] = dev[6] = 1;
    memcpy(cfg + sizeof config, voice, sizeof voice);
    bytes += sizeof voice; record[0] = (uint8_t)bytes;
    cfg[2] = (uint8_t)(sizeof config + sizeof voice); cfg[4] = 2;
    CHECK("existing dual-mode adapter still accepted", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_READY);
    CHECK("zero bandwidth SCO endpoints retained", result.endpoints.sco_in == 0x83 && result.endpoints.sco_out == 3);
    cfg[sizeof config + 4] = 0;
    cfg[2] = (uint8_t)(sizeof config + 9); record[0] = (uint8_t)(32 + 18 + sizeof config + 9);
    CHECK("empty SCO alternate permits HCI", btv_usb_service_decode(record, record[0], 0, &result) == BTV_USB_READY);
    memcpy(cfg + sizeof config, voice, sizeof voice);
    memcpy(cfg + sizeof config + sizeof voice, voice, sizeof voice);
    cfg[sizeof config + sizeof voice + 3] = 1;
    cfg[sizeof config + sizeof voice + 9 + 4] = 9;
    cfg[sizeof config + sizeof voice + 16 + 4] = 9;
    bytes = 32 + 18 + sizeof config + 2 * sizeof voice;
    record[0] = (uint8_t)bytes;
    cfg[2] = (uint8_t)(sizeof config + 2 * sizeof voice); cfg[4] = 2;
    CHECK("valid active voice alternate still accepted", btv_usb_service_decode(record, bytes, 1, &result) == BTV_USB_READY &&
          result.endpoints.sco_in_packet == 9 && result.endpoints.sco_out_packet == 9);
    cfg[sizeof config + sizeof voice + 16 + 2] = 0x84;
    CHECK("two SCO input endpoints rejected", btv_usb_service_decode(record, bytes, 1, &result) == BTV_USB_INVALID);
    cfg[sizeof config + 5] = 0xff;
    CHECK("unrelated interface does not hide HCI", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_READY &&
          result.endpoints.sco_in == 0 && result.endpoints.sco_out == 0);
    memcpy(cfg, config, sizeof config);
    cfg[18 + 2] = 0x82;
    memset(&ep, 0x5a, sizeof ep);
    CHECK("duplicate HCI endpoint rejected", btv_usb_select(cfg, sizeof config, 0, &ep) == BTV_USB_INVALID);
    CHECK("truncated descriptor rejected", btv_usb_select(config, sizeof config - 1, 0, &ep) == BTV_USB_INVALID);
}

int main(void)
{
    static struct h4_rx p;
    /* Command Complete for Reset, as the Pinebook's controller sends it. */
    static const uint8_t reset_done[] = { 4, 0x0E, 4, 1, 3, 0x0C, 0 };
    static const uint8_t acl[] = { 2, 0x01, 0x20, 5, 0, 1, 2, 3, 4, 5 };
    uint8_t out[300], params[6], status = 9;
    size_t at = 0, n;
    uint16_t op;
    const uint8_t *pp;
    uint8_t pl;
    /* two .hcd records: Write RAM (0xFC4C) with 3 bytes, Launch RAM (0xFC4E) */
    static const uint8_t hcd[] = { 0x4C, 0xFC, 3, 0xAA, 0xBB, 0xCC,
                                   0x4E, 0xFC, 4, 1, 2, 3, 4 };

    h4_rx_init(&p);
    CHECK("an event is one packet", feed(&p, reset_done, sizeof reset_done) == 1);
    CHECK("its type", p.type == H4_EVENT);
    CHECK("its length, header included", p.length == 6);
    CHECK("its bytes", p.buf[0] == 0x0E && p.buf[5] == 0);
    CHECK("an ACL packet", feed(&p, acl, sizeof acl) == 1 && p.type == H4_ACL &&
          p.length == 9 && p.buf[4] == 1);
    CHECK("two in a row", feed(&p, reset_done, 3) == 0 &&
          feed(&p, reset_done + 3, 4) == 1);
    /* a bad type byte is skipped, and the next packet is still found */
    {
        static const uint8_t junk[] = { 0x77, 0x00, 4, 0x0E, 4, 1, 3, 0x0C, 0 };
        h4_rx_init(&p);
        CHECK("junk then a packet", feed(&p, junk, sizeof junk) == 1);
        CHECK("junk was counted", p.dropped == 2);
    }
    /* an event with no payload */
    {
        static const uint8_t bare[] = { 4, 0x05, 0 };
        h4_rx_init(&p);
        CHECK("an empty event", feed(&p, bare, sizeof bare) == 1 && p.length == 2);
    }
    /* an over-long ACL packet is not reported, and the stream goes on */
    {
        uint8_t big[4 + 1 + 1200] = { 2, 0x01, 0x20, 0xB0, 0x04 };
        h4_rx_init(&p);
        CHECK("oversize is dropped", feed(&p, big, sizeof big) == 0 && p.oversize == 1);
        CHECK("and the next one is found", feed(&p, reset_done, sizeof reset_done) == 1);
    }

    n = h4_command(out, sizeof out, 0x0C03, NULL, 0);
    CHECK("Reset command", n == 4 && out[0] == 1 && out[1] == 3 && out[2] == 0x0C && out[3] == 0);
    n = h4_command(out, 3, 0x0C03, NULL, 0);
    CHECK("no room", n == 0);
    CHECK("completion matches", hci_command_done(reset_done + 1, 6, 0x0C03, &status) && status == 0);
    CHECK("completion for another opcode", !hci_command_done(reset_done + 1, 6, 0x1001, &status));
    {
        static const uint8_t cs[] = { 0x0F, 4, 0x12, 1, 0x2E, 0xFC };
        CHECK("command status", hci_command_done(cs, sizeof cs, 0xFC2E, &status) && status == 0x12);
    }

    CHECK("115200 from 24 MHz", uart_divisor(24000000u, 115200u) == 13);
    CHECK("1.5 Mbaud from 24 MHz", uart_divisor(24000000u, 1500000u) == 1);
    CHECK("never zero", uart_divisor(1000u, 3000000u) == 1);
    bcm_baud_params(params, 1500000u);
    CHECK("baud command parameters", params[0] == 0 && params[1] == 0 &&
          params[2] == 0x60 && params[3] == 0xE3 && params[4] == 0x16 && params[5] == 0);

    CHECK("first record", hcd_next(hcd, sizeof hcd, &at, &op, &pp, &pl) && op == 0xFC4C &&
          pl == 3 && pp[0] == 0xAA);
    CHECK("second record", hcd_next(hcd, sizeof hcd, &at, &op, &pp, &pl) && op == 0xFC4E && pl == 4);
    CHECK("end of the file", !hcd_next(hcd, sizeof hcd, &at, &op, &pp, &pl));
    at = 0;
    CHECK("a record running past the end", !hcd_next(hcd, 5, &at, &op, &pp, &pl));
    usb_checks();
    return check_summary("uart and usb");
}
