# Copyright (c) RISC OS Technologies 2026. All rights reserved.
# Closed source — not for redistribution.
"""Exercise actual native control submission/poll against the actual provider."""
from pathlib import Path
import sys
base, generated, out = map(Path, sys.argv[1:])
provider = generated.read_text().replace('int main(void) {', 'static int provider_tests(void) {', 1)
src = (base / 'port/c/native_usb').read_text()
host = (base / 'port/c/host_bridge').read_text()
def part(start, end):
    return src[src.index(start):src.index(end, src.index(start))]
code = (part('static int bulk_output_kind(', 'static int service_connected(') +
        part('static btv_native_usb_ticket *find_ticket(', 'static int find_alternate(') +
        part('int btv_native_usb_control_supported(', 'static int poll_input(') +
        part('int btv_native_usb_poll(', 'int btv_native_usb_cancel('))
bridge = host[host.index('int btv_host_bridge_usb_control('):host.index('int btv_host_bridge_poll(')]
pre = r'''
#include "native_usb.h"
#define USB_STATUS_PENDING 0u
#define USB_STATUS_COMPLETE 1u
#define USB_STATUS_NAK 2u
#define USB_STATUS_STALL 3u
#define USB_STATUS_RETRY 4u
#define USB_STATUS_TIMEOUT 5u
#define USB_STATUS_INACTIVE 6u
static struct fake_device provider_dev;
static struct ugen_softc provider;
static btv_native_usb native_backend;
static int selected_backend;
#define BRIDGE_NATIVE 1
static unsigned caps=7, length_mode, releases, fail_release;
static int supports_control_length(const char *name) { (void)name; return (caps & 7)==7; }
static int control_submit_words(const btv_usb_device *device, uint8_t *data, uint32_t r3, uint32_t r4, volatile uint8_t **status) {
    usb_device_request_t req={(uint8_t)r3, (uint16_t)(r4 >> 16)};
    (void)device; return async_control_start(&provider,&req,data,status)==NULL;
}
static int control_length(const char *device, volatile uint8_t *status, uint32_t *n) {
    (void)device; if (length_mode==1) return 0;
    if (length_mode==2) { *n=999; return 1; }
    return async_control_length(&provider,status,n)==NULL;
}
static int release_control(const char *device, volatile uint8_t *status) {
    (void)device; ++releases; if (fail_release) { --fail_release; return 0; }
    return async_control_release(&provider,status)==NULL;
}
static void trace_note(btv_native_usb *t,uint8_t code,uint32_t a,uint32_t b) {(void)t;(void)code;(void)a;(void)b;}
static int poll_input(btv_native_usb *t,btv_native_usb_ticket *k,btv_host_bridge_completion *c)
{(void)t;(void)k;(void)c;return -99;}
static int poll_output(btv_native_usb *t,btv_native_usb_ticket *k,btv_host_bridge_completion *c)
{(void)t;(void)k;(void)c;return -99;}
'''
post = r'''
static void reset_all(void) {
    memset(&provider,0,sizeof provider); provider.sc_udev=&provider_dev;
    memset(&native_backend,0,sizeof native_backend); native_backend.opened=1;
    selected_backend=BRIDGE_NATIVE; caps=7; length_mode=0; releases=0; fail_release=0;
    scheduled=NULL; transfer_result=USBD_IN_PROGRESS;
}
int main(void) {
    btv_host_bridge_completion c; uint32_t ticket=123; struct xfer *x;
    uint8_t output[4]={1,2,3,4}; int n;
    assert(provider_tests()==0); reset_all();
    selected_backend=0;
    assert(btv_host_bridge_usb_control(0x63c0,0x40000,NULL,4,&ticket)==BTV_HOST_BRIDGE_UNSUPPORTED && ticket==0);
    selected_backend=BRIDGE_NATIVE;
    for(n=0;n<7;++n) {caps=n; ticket=1;
        assert(btv_host_bridge_usb_control(0x63c0,0x40000,NULL,4,&ticket)==BTV_HOST_BRIDGE_UNSUPPORTED && ticket==0 && !scheduled);}
    caps=7;
    assert(btv_native_usb_control_supported(&native_backend));
    assert(btv_host_bridge_usb_control(0x6300,0x40000,NULL,4,&ticket)==BTV_HOST_BRIDGE_INVALID);
    assert(btv_host_bridge_usb_control(0x63c0,0x30000,NULL,4,&ticket)==BTV_HOST_BRIDGE_INVALID);
    assert(btv_host_bridge_usb_control(0x63c0,0x40000,output,4,&ticket)==BTV_HOST_BRIDGE_INVALID);
    assert(btv_host_bridge_usb_control(0x6340,0x40000,NULL,4,&ticket)==BTV_HOST_BRIDGE_INVALID);
    assert(btv_host_bridge_usb_control(0x63c0,0x40000,NULL,4,&ticket)==BTV_HOST_BRIDGE_OK && ticket);
    assert(btv_native_usb_poll(&native_backend,ticket,&c)==BTV_HOST_BRIDGE_PENDING);
    begin(); x=provider.control[0].xfer; memcpy(x->buffer,"xy",2); complete(x,USBD_NORMAL_COMPLETION,2);
    assert(btv_native_usb_poll(&native_backend,ticket,&c)==BTV_HOST_BRIDGE_OK);
    assert(c.kind==BTV_HOST_BRIDGE_CONTROL_IN && !c.error && c.bytes==2 && !memcmp(c.data,"xy",2) && releases==1);
    assert(btv_host_bridge_usb_control(0x63c0,0x40000,NULL,4,&ticket)==BTV_HOST_BRIDGE_OK);
    begin(); x=provider.control[0].xfer; complete(x,USBD_NORMAL_COMPLETION,0);
    assert(btv_native_usb_poll(&native_backend,ticket,&c)==BTV_HOST_BRIDGE_OK && !c.error && c.bytes==0);
    for(n=1;n<=2;++n) {
        assert(btv_host_bridge_usb_control(0x63c0,0x40000,NULL,4,&ticket)==BTV_HOST_BRIDGE_OK);
        begin(); x=provider.control[0].xfer; complete(x,USBD_NORMAL_COMPLETION,4); length_mode=n;
        assert(btv_native_usb_poll(&native_backend,ticket,&c)==BTV_HOST_BRIDGE_OK && c.error && c.bytes==0);
        length_mode=0;
    }
    assert(btv_host_bridge_usb_control(0x6340,0x40000,output,4,&ticket)==BTV_HOST_BRIDGE_OK);
    output[0]=9; begin(); x=provider.control[0].xfer; assert(((uint8_t *)x->buffer)[0]==1);
    complete(x,USBD_NORMAL_COMPLETION,4);
    assert(btv_native_usb_poll(&native_backend,ticket,&c)==BTV_HOST_BRIDGE_OK && c.kind==BTV_HOST_BRIDGE_CONTROL_OUT && !c.error);
    assert(btv_host_bridge_usb_control(0x7401025e,0x00041890,output,4,&ticket)==BTV_HOST_BRIDGE_OK);
    begin(); x=provider.control[0].xfer; complete(x,USBD_NORMAL_COMPLETION,3);
    assert(btv_native_usb_poll(&native_backend,ticket,&c)==BTV_HOST_BRIDGE_OK && c.error && !c.bytes);
    assert(btv_host_bridge_usb_control(0x6340,0,NULL,0,&ticket)==BTV_HOST_BRIDGE_OK);
    begin(); x=provider.control[0].xfer; complete(x,USBD_NORMAL_COMPLETION,0);
    assert(btv_native_usb_poll(&native_backend,ticket,&c)==BTV_HOST_BRIDGE_OK && !c.error && !c.bytes);
    assert(btv_host_bridge_usb_control(0x63c0,0x40000,NULL,4,&ticket)==BTV_HOST_BRIDGE_OK);
    begin(); x=provider.control[0].xfer; memcpy(x->buffer,"ok",2); complete(x,USBD_NORMAL_COMPLETION,2);
    fail_release=1; assert(btv_native_usb_poll(&native_backend,ticket,&c)==BTV_HOST_BRIDGE_IO_ERROR);
    assert(native_backend.tickets[0].id==ticket && native_backend.tickets[0].control_status);
    assert(btv_native_usb_poll(&native_backend,ticket,&c)==BTV_HOST_BRIDGE_OK && c.bytes==2 && !memcmp(c.data,"ok",2));
    assert(btv_host_bridge_usb_control(0x63c0,0x40000,NULL,4,&ticket)==BTV_HOST_BRIDGE_OK);
    begin(); x=provider.control[0].xfer; native_backend.tickets[0].cancelled=1;
    complete(x,USBD_NORMAL_COMPLETION,4);
    assert(btv_native_usb_poll(&native_backend,ticket,&c)==BTV_HOST_BRIDGE_OK && c.error && !c.bytes);
    puts("vendor control bridge gates old drivers and returns exact input lengths");
    return 0;
}
'''
out.write_text(provider + pre + code + bridge + post)
