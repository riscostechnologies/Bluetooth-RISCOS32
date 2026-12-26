# Copyright (c) RISC OS Technologies 2026. All rights reserved.
# Closed source — not for redistribution.
"""Test the actual RISC OS mouse option parser with a fake variable reader."""
from pathlib import Path
import sys
base, out = map(Path, sys.argv[1:])
src=(base/'port/c/hid_riscos').read_text()
code=src[src.index('static int32_t variable_number('):src.index('void btv_hid_riscos_mouse_event(')]
pre=r'''
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "hid_riscos.h"
static const char *fake_value;
static int error;
static int *kernel_read_var_val(const char *name, char *buffer, uint32_t *length)
{
    size_t n;
    if (strcmp(name,"Bluetooth$MouseScale") || !fake_value) return &error;
    n=strlen(fake_value); if (n>*length) return &error;
    memcpy(buffer,fake_value,n);*length=(uint32_t)n;return NULL;
}
'''
post=r'''
int main(void)
{
    btv_hid_riscos r; btv_hid_mouse m;
    memset(&r,0,sizeof r);memset(&m,0,sizeof m);r.options_epoch=12;
    fake_value="200";load_options(&r,&m);assert(m.opt.scale_q8==512 && m.options_epoch==12);
    fake_value="0";load_options(&r,&m);assert(m.opt.scale_q8==16);
    fake_value="2147483647";load_options(&r,&m);assert(m.opt.scale_q8==INT32_MAX);
    fake_value="2147483648";load_options(&r,&m);assert(m.opt.scale_q8==256);
    fake_value="999999999999999";load_options(&r,&m);assert(m.opt.scale_q8==256);
    fake_value="not-a-number";load_options(&r,&m);assert(m.opt.scale_q8==256);
    fake_value=NULL;load_options(&r,&m);assert(m.opt.scale_q8==256 && m.opt.accel);
    puts("mouse options reject overflow and clamp scaling");return 0;
}
'''
out.write_text(pre+code+post)
