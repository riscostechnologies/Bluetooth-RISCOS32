/* Copyright (c) RISC OS Technologies 2026. All rights reserved.
 * Closed source — not for redistribution. */
/* Run the real Pi UART startup cases with a fake controller and firmware. */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include "check.h"
#include "btuartcalc.h"

enum { RB_RESET_WAIT, RB_POWER_OFF, RB_MINI_WAIT, RB_MINI_PAUSE,
       RB_RECORD_WAIT, RB_LAUNCH_PAUSE, RB_RESET2_WAIT, RB_VERSION_WAIT };
enum { OP_RESET = 0x0c03, OP_READ_VERSION = 0x1001, REPLY_MS = 1000 };
#define PATCH_NAME "BCM4345C0"
static struct {
    const uint8_t *patch;
    uint32_t patch_bytes, records, since, awaiting;
    size_t patch_at;
    int state, reply_ready, attempts, power_retry;
} r5;
static const uint8_t good[] = { 0x4c, 0xfc, 1, 0xaa, 0x4e, 0xfc, 0 };
static const uint8_t bad[] = { 0x4c, 0xfc, 1, 0xaa, 0x4e };
static const uint8_t *fixture;
static uint32_t fixture_size;
static int status, commands, freed;
static uint8_t reply_status(void) { return (uint8_t)status; }
static const uint8_t *btm_firmware_load(const char *name, uint32_t *n)
{ (void)name; *n = fixture_size; return fixture; }
static int boot_command(uint16_t op, const uint8_t *p, uint8_t n)
{ (void)p; (void)n; commands++; r5.awaiting = op; r5.reply_ready = 0; return 1; }
static uint32_t now_ms(void) { return 500; }
static void note(const char *s) { (void)s; }
static int bt_on(int on) { (void)on; return 1; }
static void rx_reset(void) {}
static void release_patch(void) { if (r5.patch) freed++; r5.patch = NULL; }
static int boot_fail(const char *reason)
{ (void)reason; release_patch(); return -1; }
static int send_record(void)
{
    uint16_t op; const uint8_t *params; uint8_t len;
    if (!hcd_next(r5.patch, r5.patch_bytes, &r5.patch_at, &op, &params, &len)) return 0;
    ++r5.records;
    return boot_command(op, params, len) ? 1 : -1;
}
static int step(uint32_t waited)
{
    int sent;
    char text[200];
    switch (r5.state) {
#include "ro5_boot_cases.h"
    default: break;
    }
    return 0;
}
int main(void)
{
    fixture = bad; fixture_size = sizeof bad; r5.state = RB_RESET_WAIT;
    r5.reply_ready = 1;
    CHECK("Pi refuses truncated firmware before minidriver", step(0) == -1 && commands == 0 && freed == 1);
    fixture = good; fixture_size = sizeof good; r5.state = RB_RESET_WAIT;
    r5.reply_ready = 1;
    CHECK("Pi starts valid firmware", step(0) == 0 && r5.state == RB_MINI_WAIT && commands == 1);
    status = 1; r5.reply_ready = 1;
    CHECK("Pi stops when minidriver is refused", step(0) == -1 && commands == 1 && freed == 2);
    status = 0; r5.patch = good; r5.patch_bytes = sizeof good;
    r5.state = RB_MINI_WAIT; r5.reply_ready = 1;
    CHECK("Pi advances after minidriver succeeds", step(0) == 0 && r5.state == RB_MINI_PAUSE);
    CHECK("Pi sends first valid record", step(50) == 0 && r5.state == RB_RECORD_WAIT && commands == 2);
    status = 1; r5.reply_ready = 1;
    CHECK("Pi stops when a patch record is refused", step(0) == -1 && commands == 2 && freed == 3);
    status = 0; r5.patch = good; r5.patch_bytes = sizeof good; r5.patch_at = 0; r5.records = 0;
    r5.state = RB_MINI_PAUSE;
    CHECK("Pi sends a complete patch", step(50) == 0 && commands == 3);
    r5.reply_ready = 1;
    CHECK("Pi advances to the second record", step(0) == 0 && commands == 4);
    r5.reply_ready = 1;
    CHECK("Pi completes valid records", step(0) == 0 && r5.state == RB_LAUNCH_PAUSE && freed == 4);
    r5.state = RB_RESET2_WAIT; r5.reply_ready = 1; status = 1;
    CHECK("Pi stops when post-patch reset is refused", step(0) == -1 && commands == 4);
    status = 0; r5.reply_ready = 1;
    CHECK("Pi proceeds after post-patch reset", step(0) == 0 && r5.state == RB_VERSION_WAIT && commands == 5);
    return check_summary("Pi UART firmware startup");
}
