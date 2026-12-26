# Copyright (c) RISC OS Technologies 2026. All rights reserved.
# Closed source — not for redistribution.
"""Compile the actual USBDriver control functions against a fake USB provider."""
from pathlib import Path
import sys

source = (Path(sys.argv[1]) / 'port/usbdriver-colin/usbmodule').read_text()
source = source[source.index('static uint8_t async_control_status('):
                source.index('\n/*---------------------------------------------------------------------------*/\n\n_kernel_oserror* driver', source.index('static uint8_t async_control_status('))]
pre = r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint32_t u_int32_t;
typedef uint16_t u_int16_t;
typedef int usbd_status;
typedef void *usbd_private_handle;
typedef struct { int unused; } _kernel_swi_regs;
typedef struct { int unused; } _kernel_oserror;
typedef struct { uint8_t bmRequestType; uint16_t wLength; } usb_device_request_t;
#define UGETW(x) (x)
#define UT_READ 0x80
#define USBD_NORMAL_COMPLETION 0
#define USBD_STALLED 1
#define USBD_TIMEOUT 2
#define USBD_IOERROR 3
#define USBD_IN_PROGRESS 4
#define USBD_SHORT_XFER_OK 1
#define USBD_NO_COPY 2
#define USBD_FORCE_SHORT_XFER 4
#define USBD_NO_TIMEOUT 0
#define E_BadRequest 1
#define E_NoMem 2
#define ASYNC_CONTROL_SLOTS 16
#define CONTROL_STATUS_PENDING 0
#define CONTROL_STATUS_COMPLETE 1
#define CONTROL_STATUS_STALL 3
#define CONTROL_STATUS_TIMEOUT 5
#define CONTROL_STATUS_INACTIVE 6
struct xfer;
typedef struct xfer *usbd_xfer_handle;
typedef void (*usb_callback)(usbd_xfer_handle, usbd_private_handle, usbd_status);
struct xfer { void *buffer, *owned, *priv; uint32_t actlen; usb_callback callback; unsigned flags; };
struct fake_device { void *default_pipe; };
struct ugen_softc;
struct async_control_slot { struct ugen_softc *device; usbd_xfer_handle xfer; usb_device_request_t request; void *data; u_int32_t actual_length; volatile uint8_t status; bool allocated, scheduled; };
struct ugen_softc { struct fake_device *sc_udev; struct async_control_slot control[16]; bool dying; };
static _kernel_oserror err;
static _kernel_oserror *uerror(int e) { (void)e; return &err; }
static _kernel_oserror *async_control_begin(_kernel_swi_regs *,void *,void *);
static void *scheduled;
static int aborts, frees;
static usbd_status transfer_result = USBD_IN_PROGRESS;
static _kernel_oserror *callx_add_callback(void *fn, void *p) { (void)fn; scheduled=p; return NULL; }
static void callx_remove_callback(void *fn, void *p) { (void)fn; assert(scheduled==p); scheduled=NULL; }
static usbd_xfer_handle usbd_alloc_xfer(void *dev) { (void)dev; return calloc(1,sizeof(struct xfer)); }
static void *usbd_alloc_buffer(usbd_xfer_handle x, unsigned n) { x->owned=calloc(1,n); x->buffer=x->owned; return x->buffer; }
static void usbd_free_xfer(usbd_xfer_handle x) { ++frees; free(x->owned); free(x); }
static void usbd_setup_default_xfer(usbd_xfer_handle x, void *dev, void *priv, unsigned timeout, void *request, void *buf, unsigned len, unsigned flags, usb_callback cb) { (void)dev;(void)timeout;(void)request;(void)len; x->priv=priv; x->buffer=buf; x->flags=flags; x->callback=cb; }
static usbd_status usbd_transfer(usbd_xfer_handle x) { (void)x; return transfer_result; }
static void usbd_abort_pipe(void *pipe) { (void)pipe; ++aborts; }
'''
post = r'''
static void begin(void) { void *p=scheduled; assert(p); scheduled=NULL; async_control_begin(NULL,NULL,p); }
static void complete(struct xfer *x, int status, unsigned n) { x->actlen=n; x->callback(x,x->priv,status); }
int main(void) {
    struct fake_device dev={0}; struct ugen_softc u={0};
    usb_device_request_t req={UT_READ,8}; volatile uint8_t *ticket, foreign=0;
    unsigned length=999; uint8_t data[10]; struct xfer *x;
    u.sc_udev=&dev; memset(data,0xa5,sizeof data);
    assert(async_control_start(&u,&req,NULL,&ticket));
    assert(!async_control_start(&u,&req,data,&ticket));
    assert(async_control_length(&u,&foreign,&length));
    assert(async_control_length(&u,ticket,&length));
    begin(); x=u.control[0].xfer;
    assert(x && x->buffer != data && (x->flags & USBD_NO_COPY));
    memcpy(x->buffer,"ABC",3); complete(x,USBD_NORMAL_COMPLETION,3);
    assert(*ticket==CONTROL_STATUS_COMPLETE && !async_control_length(&u,ticket,&length) && length==3);
    assert(!memcmp(data,"ABC",3) && data[3]==0xa5 && data[8]==0xa5);
    assert(!async_control_release(&u,ticket)); assert(async_control_length(&u,ticket,&length));
    assert(async_control_release(&u,ticket));
    memset(data,0xa5,sizeof data); assert(!async_control_start(&u,&req,data,&ticket)); begin(); x=u.control[0].xfer;
    memset(x->buffer,'Q',8); complete(x,USBD_NORMAL_COMPLETION,9);
    assert(*ticket==CONTROL_STATUS_INACTIVE && data[0]==0xa5 && async_control_length(&u,ticket,&length));
    assert(!async_control_release(&u,ticket));
    assert(!async_control_start(&u,&req,data,&ticket)); begin(); x=u.control[0].xfer;
    memcpy(x->buffer,"bad",3); complete(x,USBD_STALLED,3);
    assert(*ticket==CONTROL_STATUS_STALL && data[0]==0xa5 && async_control_length(&u,ticket,&length));
    assert(!async_control_release(&u,ticket));
    assert(!async_control_start(&u,&req,data,&ticket)); begin(); x=u.control[0].xfer;
    complete(x,USBD_NORMAL_COMPLETION,0); assert(!async_control_length(&u,ticket,&length) && length==0);
    assert(!async_control_release(&u,ticket));
    assert(!async_control_start(&u,&req,data,&ticket)); assert(async_control_release(&u,ticket));
    begin(); x=u.control[0].xfer; memcpy(x->buffer,"12345678",8);
    complete(x,USBD_NORMAL_COMPLETION,8); assert(!async_control_length(&u,ticket,&length) && length==8);
    assert(!memcmp(data,"12345678",8) && data[8]==0xa5); assert(!async_control_release(&u,ticket));
    req.bmRequestType=0; memcpy(data,"12345678",8);
    assert(!async_control_start(&u,&req,data,&ticket)); begin(); x=u.control[0].xfer;
    assert((x->flags & USBD_NO_COPY) && !memcmp(x->buffer,data,8));
    data[0]='X'; assert(((char *)x->buffer)[0]=='1'); complete(x,USBD_NORMAL_COMPLETION,8);
    assert(!async_control_length(&u,ticket,&length) && length==8); assert(!async_control_release(&u,ticket));
    transfer_result=USBD_IOERROR; assert(!async_control_start(&u,&req,data,&ticket)); begin();
    assert(*ticket==CONTROL_STATUS_INACTIVE); assert(!async_control_release(&u,ticket)); transfer_result=USBD_IN_PROGRESS;
    req.bmRequestType=UT_READ; memset(data,0xa5,sizeof data);
    assert(!async_control_start(&u,&req,data,&ticket)); begin(); x=u.control[0].xfer;
    memset(x->buffer,'Z',8); async_control_abort_all(&u); assert(aborts==1 && x->priv==NULL);
    complete(x,USBD_NORMAL_COMPLETION,8); assert(data[0]==0xa5);
    memset(&u,0,sizeof u); u.sc_udev=&dev;
    assert(!async_control_start(&u,&req,data,&ticket)); async_control_abort_all(&u);
    assert(!scheduled && *ticket==CONTROL_STATUS_INACTIVE && aborts==1);
    puts("USBDriver control reads retain ownership and report actual lengths");
    return 0;
}
'''
Path(sys.argv[2]).write_text(pre + source + post)
