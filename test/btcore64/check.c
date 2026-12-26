/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (C) RISC OS Technologies 2026 */
#include "check.h"
int check_run, check_failed;
int check_summary(const char *suite)
{
    printf("%s: %d checks, %d failures\n", suite, check_run, check_failed);
    return check_failed != 0;
}

/* Tests without a vendor-control provider deliberately report it absent. */
__attribute__((weak)) int btv_host_bridge_usb_control(unsigned int r3, unsigned int r4,
                                                    const unsigned char *data,
                                                    unsigned int bytes,
                                                    unsigned int *ticket)
{
    (void)r3; (void)r4; (void)data; (void)bytes;
    if (ticket != 0) *ticket = 0;
    return -3;
}
